//===- NOSImageFile.cpp - Nocturne 64-bit .NOS image reader ---------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/Object/NOS.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/Object/Error.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;
using namespace llvm::object;

static Error imageParseError(Twine Msg) {
  return make_error<GenericBinaryError>(Msg, object_error::parse_failed);
}

static bool isKnownNOSTableKind(uint64_t Kind) {
  return Kind >= NOS_TABLE_STRINGS && Kind <= NOS_TABLE_KERNEL;
}

template <typename T>
static Error parseFixedTable(const uint8_t *Buf, const nos_table &T,
                             const char *Name, std::vector<T> &Out) {
  if (T.bytes == 0)
    return Error::success();
  uint64_t Stride = T.entry_bytes ? T.entry_bytes : sizeof(T);
  if (Stride < sizeof(T))
    return imageParseError(Twine(".NOS ") + Name + " entry_bytes too small");
  if (T.bytes % Stride != 0)
    return imageParseError(Twine(".NOS ") + Name +
                           " bytes not a multiple of entry_bytes");
  uint64_t Count = T.bytes / Stride;
  Out.reserve(Out.size() + static_cast<size_t>(Count));
  for (uint64_t I = 0; I < Count; ++I)
    Out.push_back(readNOSStruct<T>(Buf + T.offset + I * Stride));
  return Error::success();
}

NOSImageFile::NOSImageFile(MemoryBufferRef Source, Error &Err)
    : NOSObjectFileBase(ID_NOSImage, Source) {
  ErrorAsOutParameter ErrAsOutParam(Err);

  const uint8_t *Buf = base();
  const uint64_t FileSize = Data.getBufferSize();

  if (FileSize < sizeof(nos_image_head)) {
    Err = imageParseError(".NOS image is smaller than nos_image_head");
    return;
  }

  Head = readNOSStruct<nos_image_head>(Buf);
  if (Head.magic != NOS_MAGIC_U64) {
    Err = imageParseError(".NOS invalid magic");
    return;
  }
  if (Head.kind < NOS_KIND_PROGRAM || Head.kind > NOS_KIND_KERNEL) {
    Err = imageParseError(".NOS invalid image kind");
    return;
  }
  if (Head.machine != NOS_MACHINE_X86_64) {
    Err = imageParseError(".NOS unsupported machine");
    return;
  }
  if (Head.head_bytes < sizeof(nos_image_head) || Head.head_bytes > FileSize) {
    Err = imageParseError(".NOS invalid head_bytes");
    return;
  }
  if (Head.page_bytes < NOS_PAGE_BYTES || !isPowerOf2_64(Head.page_bytes)) {
    Err = imageParseError(".NOS invalid page_bytes");
    return;
  }
  if (Head.image_bytes > FileSize) {
    Err = imageParseError(".NOS image_bytes exceeds file size");
    return;
  }

  if (!checkNOSArrayRange(FileSize, Head.features, Head.feature_count,
                          sizeof(uint64_t), sizeof(uint64_t))) {
    Err = imageParseError(".NOS features array out of bounds");
    return;
  }
  Features.reserve(static_cast<size_t>(Head.feature_count));
  for (uint64_t I = 0; I < Head.feature_count; ++I) {
    Features.push_back(
        support::endian::read64le(Buf + Head.features + I * sizeof(uint64_t)));
  }

  if (!checkNOSArrayRange(FileSize, Head.regions, Head.region_count,
                          Head.region_bytes, sizeof(nos_region))) {
    Err = imageParseError(".NOS region table out of bounds");
    return;
  }
  Regions.reserve(static_cast<size_t>(Head.region_count));
  for (uint64_t I = 0; I < Head.region_count; ++I) {
    nos_region R =
        readNOSStruct<nos_region>(Buf + Head.regions + I * Head.region_bytes);
    if (R.kind < NOS_REGION_CODE || R.kind > NOS_REGION_ZERO) {
      Err = imageParseError(".NOS unknown region kind");
      return;
    }
    if (R.bytes > UINT64_MAX - R.offset) {
      Err = imageParseError(".NOS region offset + bytes overflows");
      return;
    }
    if (R.kind == NOS_REGION_ZERO) {
      if (R.offset < Head.image_bytes) {
        Err = imageParseError(".NOS ZERO region starts before image_bytes");
        return;
      }
    } else {
      if (!checkNOSRange(Head.image_bytes, R.offset, R.bytes)) {
        Err = imageParseError(".NOS mapped region exceeds image_bytes");
        return;
      }
    }
    Regions.push_back(R);
  }

  if (!checkNOSArrayRange(FileSize, Head.tables, Head.table_count,
                          Head.table_bytes, sizeof(nos_table))) {
    Err = imageParseError(".NOS table directory out of bounds");
    return;
  }
  Tables.reserve(static_cast<size_t>(Head.table_count));
  for (uint64_t I = 0; I < Head.table_count; ++I) {
    nos_table T =
        readNOSStruct<nos_table>(Buf + Head.tables + I * Head.table_bytes);
    if (!checkNOSRange(FileSize, T.offset, T.bytes)) {
      Err = imageParseError(".NOS table payload out of bounds");
      return;
    }
    if ((T.flags & NOS_TABLE_UNMAPPED) && T.bytes > 0 &&
        T.offset < Head.image_bytes) {
      Err = imageParseError(".NOS UNMAPPED table placed before image_bytes");
      return;
    }
    if (!isKnownNOSTableKind(T.kind)) {
      if (T.flags & NOS_TABLE_REQUIRED) {
        Err = imageParseError(".NOS unknown REQUIRED table");
        return;
      }
    }
    Tables.push_back(T);
  }

  // Parse STRINGS and SHAPES first so references in the header and other tables
  // can be validated.
  if (const nos_table *StrTab = findTable(NOS_TABLE_STRINGS)) {
    Strings = StringRef(reinterpret_cast<const char *>(Buf + StrTab->offset),
                        static_cast<size_t>(StrTab->bytes));
  }
  if (const nos_table *ShapeTab = findTable(NOS_TABLE_SHAPES)) {
    if ((ShapeTab->offset & 7) != 0 || (ShapeTab->bytes & 7) != 0) {
      Err = imageParseError(".NOS SHAPES table must be 8-byte aligned");
      return;
    }
    Shapes = StringRef(reinterpret_cast<const char *>(Buf + ShapeTab->offset),
                       static_cast<size_t>(ShapeTab->bytes));
  }

  if (Head.name_bytes > 0) {
    if (!checkNOSRange(Strings.size(), Head.name, Head.name_bytes)) {
      Err = imageParseError(".NOS image name out of STRINGS bounds");
      return;
    }
    ImageName = getNOSString(Head.name, Head.name_bytes);
  }

  // Parse all known tables.
  for (const nos_table &T : Tables) {
    switch (T.kind) {
    case NOS_TABLE_STRINGS:
    case NOS_TABLE_SHAPES:
      break;
    case NOS_TABLE_ADDRESS_MAP: {
      if (T.bytes == 0)
        break;
      if (T.bytes < sizeof(uint64_t)) {
        Err = imageParseError(".NOS ADDRESS_MAP too small for entry_count");
        return;
      }
      uint64_t Count = support::endian::read64le(Buf + T.offset);
      if (!checkNOSArrayRange(T.bytes, sizeof(uint64_t), Count,
                              sizeof(nos_address_map),
                              sizeof(nos_address_map))) {
        Err = imageParseError(".NOS ADDRESS_MAP headers out of bounds");
        return;
      }
      AddressMaps.reserve(static_cast<size_t>(Count));
      for (uint64_t I = 0; I < Count; ++I) {
        nos_address_map AM = readNOSStruct<nos_address_map>(
            Buf + T.offset + sizeof(uint64_t) + I * sizeof(nos_address_map));
        if (AM.word_count > UINT64_MAX / 8 ||
            !checkNOSRange(Head.image_bytes, AM.region_offset,
                           AM.word_count * 8)) {
          Err = imageParseError(".NOS ADDRESS_MAP target range out of bounds");
          return;
        }
        uint64_t MinBits = (AM.word_count / 8) + ((AM.word_count % 8) != 0);
        if (AM.bits_bytes < MinBits ||
            !checkNOSRange(T.bytes, AM.bits_offset, AM.bits_bytes)) {
          Err = imageParseError(".NOS ADDRESS_MAP bitmap out of bounds");
          return;
        }
        ArrayRef<uint8_t> Bits(Buf + T.offset + AM.bits_offset,
                               static_cast<size_t>(AM.bits_bytes));
        AddressMaps.push_back({AM, Bits});
      }
      break;
    }
    case NOS_TABLE_ADDRESS_LIST: {
      if (Error E = parseFixedTable(Buf, T, "ADDRESS_LIST", AddressList)) {
        Err = std::move(E);
        return;
      }
      for (uint64_t Off : AddressList) {
        if (!checkNOSRange(Head.image_bytes, Off, sizeof(uint64_t))) {
          Err = imageParseError(".NOS ADDRESS_LIST entry out of bounds");
          return;
        }
      }
      break;
    }
    case NOS_TABLE_LIBRARIES: {
      if (Error E = parseFixedTable(Buf, T, "LIBRARIES", Libraries)) {
        Err = std::move(E);
        return;
      }
      for (const nos_library &L : Libraries) {
        if (!checkNOSRange(Strings.size(), L.name, L.name_bytes)) {
          Err = imageParseError(".NOS library name out of STRINGS bounds");
          return;
        }
      }
      break;
    }
    case NOS_TABLE_IMPORTS: {
      if (Error E = parseFixedTable(Buf, T, "IMPORTS", Imports)) {
        Err = std::move(E);
        return;
      }
      for (const nos_import &Imp : Imports) {
        if (!checkNOSRange(Strings.size(), Imp.name, Imp.name_bytes)) {
          Err = imageParseError(".NOS import name out of STRINGS bounds");
          return;
        }
        if ((Imp.shape & 7) != 0 || (Imp.shape_bytes & 7) != 0 ||
            !checkNOSRange(Shapes.size(), Imp.shape, Imp.shape_bytes)) {
          Err = imageParseError(
              ".NOS import shape out of SHAPES bounds or unaligned");
          return;
        }
        if (!checkNOSRange(Head.image_bytes, Imp.target_offset,
                           sizeof(uint64_t))) {
          Err = imageParseError(".NOS import target_offset out of bounds");
          return;
        }
      }
      break;
    }
    case NOS_TABLE_EXPORTS: {
      if (Error E = parseFixedTable(Buf, T, "EXPORTS", Exports)) {
        Err = std::move(E);
        return;
      }
      for (const nos_export &Exp : Exports) {
        if (!checkNOSRange(Strings.size(), Exp.name, Exp.name_bytes)) {
          Err = imageParseError(".NOS export name out of STRINGS bounds");
          return;
        }
        if ((Exp.shape & 7) != 0 || (Exp.shape_bytes & 7) != 0 ||
            !checkNOSRange(Shapes.size(), Exp.shape, Exp.shape_bytes)) {
          Err = imageParseError(
              ".NOS export shape out of SHAPES bounds or unaligned");
          return;
        }
      }
      break;
    }
    case NOS_TABLE_EXPORT_INDEX: {
      if (Error E = parseFixedTable(Buf, T, "EXPORT_INDEX", ExportIndex)) {
        Err = std::move(E);
        return;
      }
      break;
    }
    case NOS_TABLE_FORWARDS: {
      if (Error E = parseFixedTable(Buf, T, "FORWARDS", Forwards)) {
        Err = std::move(E);
        return;
      }
      for (const nos_forward &F : Forwards) {
        if (!checkNOSRange(Strings.size(), F.name, F.name_bytes) ||
            !checkNOSRange(Strings.size(), F.library, F.library_bytes) ||
            !checkNOSRange(Strings.size(), F.target, F.target_bytes)) {
          Err = imageParseError(".NOS forward string out of STRINGS bounds");
          return;
        }
        if ((F.shape & 7) != 0 || (F.shape_bytes & 7) != 0 ||
            !checkNOSRange(Shapes.size(), F.shape, F.shape_bytes)) {
          Err = imageParseError(
              ".NOS forward shape out of SHAPES bounds or unaligned");
          return;
        }
      }
      break;
    }
    case NOS_TABLE_THREAD: {
      if (T.bytes < sizeof(nos_thread)) {
        Err = imageParseError(".NOS THREAD table smaller than nos_thread");
        return;
      }
      nos_thread Th = readNOSStruct<nos_thread>(Buf + T.offset);
      if (Th.file_bytes > Th.total_bytes || Th.align == 0 ||
          !isPowerOf2_64(Th.align)) {
        Err = imageParseError(".NOS invalid THREAD table");
        return;
      }
      if (Th.file_bytes > 0 &&
          !checkNOSRange(Head.image_bytes, Th.template_offset, Th.file_bytes)) {
        Err = imageParseError(".NOS THREAD template out of image bounds");
        return;
      }
      if (Th.index_offset != NOS_NO_INDEX &&
          !checkNOSRange(Head.image_bytes, Th.index_offset, sizeof(uint64_t))) {
        Err = imageParseError(".NOS THREAD index_offset out of image bounds");
        return;
      }
      ThreadInfo = Th;
      break;
    }
    case NOS_TABLE_CONSTRUCTORS: {
      if (Error E = parseFixedTable(Buf, T, "CONSTRUCTORS", Constructors)) {
        Err = std::move(E);
        return;
      }
      break;
    }
    case NOS_TABLE_UNWIND: {
      if (Error E = parseFixedTable(Buf, T, "UNWIND", UnwindEntries)) {
        Err = std::move(E);
        return;
      }
      break;
    }
    case NOS_TABLE_UNWIND_DESCS: {
      if (Error E = parseFixedTable(Buf, T, "UNWIND_DESCS", UnwindDescs)) {
        Err = std::move(E);
        return;
      }
      break;
    }
    case NOS_TABLE_ATTACHED: {
      if (Error E = parseFixedTable(Buf, T, "ATTACHED", Attached)) {
        Err = std::move(E);
        return;
      }
      for (const nos_attached &A : Attached) {
        if (!checkNOSRange(Strings.size(), A.name, A.name_bytes)) {
          Err = imageParseError(".NOS attached name out of STRINGS bounds");
          return;
        }
        if (!checkNOSRange(FileSize, A.offset, A.bytes)) {
          Err = imageParseError(".NOS attached data out of file bounds");
          return;
        }
      }
      break;
    }
    case NOS_TABLE_DEBUG_ID: {
      if (T.bytes < sizeof(nos_debug_id)) {
        Err = imageParseError(".NOS DEBUG_ID table smaller than nos_debug_id");
        return;
      }
      DebugID = readNOSStruct<nos_debug_id>(Buf + T.offset);
      break;
    }
    case NOS_TABLE_PROVENANCE: {
      if (T.bytes < sizeof(nos_provenance)) {
        Err = imageParseError(
            ".NOS PROVENANCE table smaller than nos_provenance");
        return;
      }
      nos_provenance P = readNOSStruct<nos_provenance>(Buf + T.offset);
      if (!checkNOSRange(FileSize, P.hash_offset, P.hash_bytes) ||
          !checkNOSRange(FileSize, P.sig_offset, P.sig_bytes)) {
        Err = imageParseError(".NOS PROVENANCE payload out of file bounds");
        return;
      }
      Provenance = P;
      break;
    }
    case NOS_TABLE_DRIVER: {
      if (T.bytes < sizeof(nos_driver)) {
        Err = imageParseError(".NOS DRIVER table smaller than nos_driver");
        return;
      }
      nos_driver D = readNOSStruct<nos_driver>(Buf + T.offset);
      if (!checkNOSRange(Strings.size(), D.name, D.name_bytes)) {
        Err = imageParseError(".NOS driver name out of STRINGS bounds");
        return;
      }
      DriverInfo = D;
      break;
    }
    case NOS_TABLE_DRIVER_RULES:
      // Driver match rules are DDK-defined; bounds were already verified above.
      break;
    case NOS_TABLE_KERNEL: {
      if (Error E = parseFixedTable(Buf, T, "KERNEL", KernelEntries)) {
        Err = std::move(E);
        return;
      }
      break;
    }
    default:
      break;
    }
  }

  // Cross-table validations.
  for (const nos_library &L : Libraries) {
    if (!checkNOSRange(Imports.size(), L.import_first, L.import_count)) {
      Err = imageParseError(".NOS library import slice out of IMPORTS bounds");
      return;
    }
  }
  for (const nos_export_index &Idx : ExportIndex) {
    if (Idx.export_index >= Exports.size()) {
      Err = imageParseError(".NOS EXPORT_INDEX entry out of EXPORTS bounds");
      return;
    }
  }
  for (const nos_unwind &U : UnwindEntries) {
    if (U.frame_desc >= UnwindDescs.size()) {
      Err = imageParseError(".NOS UNWIND frame_desc out of UNWIND_DESCS bounds");
      return;
    }
  }

  // Build unified ObjectFile symbol view from EXPORTS + deduplicated IMPORTS.
  auto FindRegionForOffset = [&](uint64_t Offset) -> uint64_t {
    for (uint64_t I = 0; I < Regions.size(); ++I) {
      const nos_region &R = Regions[I];
      if (Offset >= R.offset && Offset - R.offset < R.bytes)
        return I;
    }
    return NOS_NO_INDEX;
  };

  ImageSymbols.reserve(Exports.size() + Imports.size());
  for (const nos_export &Exp : Exports) {
    uint64_t RegIdx = FindRegionForOffset(Exp.offset);
    SymbolRef::Type Type = SymbolRef::ST_Data;
    if (RegIdx != NOS_NO_INDEX && Regions[RegIdx].kind == NOS_REGION_CODE)
      Type = SymbolRef::ST_Function;
    StringRef Shape =
        Exp.shape_bytes ? getNOSShape(Exp.shape, Exp.shape_bytes) : StringRef();
    ImageSymbols.push_back({getNOSString(Exp.name, Exp.name_bytes), Shape,
                            Exp.offset, RegIdx,
                            SymbolRef::SF_Global | SymbolRef::SF_Exported,
                            Type});
  }

  DenseSet<std::pair<StringRef, StringRef>> SeenImports;
  for (const nos_import &Imp : Imports) {
    StringRef Name = getNOSString(Imp.name, Imp.name_bytes);
    StringRef Shape =
        Imp.shape_bytes ? getNOSShape(Imp.shape, Imp.shape_bytes) : StringRef();
    if (!SeenImports.insert({Name, Shape}).second)
      continue;
    uint32_t Flags = SymbolRef::SF_Undefined | SymbolRef::SF_Global;
    if (Imp.flags & NOS_IMPORT_OPTIONAL)
      Flags |= SymbolRef::SF_Weak;
    ImageSymbols.push_back(
        {Name, Shape, 0, NOS_NO_INDEX, Flags, SymbolRef::ST_Unknown});
  }
}

Expected<std::unique_ptr<NOSImageFile>>
NOSImageFile::create(MemoryBufferRef Source) {
  Error Err = Error::success();
  std::unique_ptr<NOSImageFile> Img(new NOSImageFile(Source, Err));
  if (Err)
    return std::move(Err);
  return std::move(Img);
}

const nos_table *NOSImageFile::findTable(uint64_t Kind) const {
  for (const nos_table &T : Tables)
    if (T.kind == Kind)
      return &T;
  return nullptr;
}

StringRef NOSImageFile::getNOSString(uint64_t Offset, uint64_t Bytes) const {
  return Strings.substr(static_cast<size_t>(Offset),
                        static_cast<size_t>(Bytes));
}

StringRef NOSImageFile::getNOSShape(uint64_t Offset, uint64_t Bytes) const {
  return Shapes.substr(static_cast<size_t>(Offset), static_cast<size_t>(Bytes));
}

StringRef NOSImageFile::getImportShape(uint64_t Index) const {
  const nos_import &Imp = Imports[Index];
  return Imp.shape_bytes ? getNOSShape(Imp.shape, Imp.shape_bytes) : StringRef();
}

StringRef NOSImageFile::getExportShape(uint64_t Index) const {
  const nos_export &Exp = Exports[Index];
  return Exp.shape_bytes ? getNOSShape(Exp.shape, Exp.shape_bytes) : StringRef();
}

StringRef NOSImageFile::getForwardShape(uint64_t Index) const {
  const nos_forward &F = Forwards[Index];
  return F.shape_bytes ? getNOSShape(F.shape, F.shape_bytes) : StringRef();
}

Expected<ArrayRef<uint8_t>> NOSImageFile::getImageBytes(uint64_t Offset,
                                                        uint64_t Bytes) const {
  if (!checkNOSRange(Head.image_bytes, Offset, Bytes))
    return imageParseError(".NOS image byte range out of bounds");
  return ArrayRef<uint8_t>(base() + Offset, static_cast<size_t>(Bytes));
}

Expected<ArrayRef<uint8_t>> NOSImageFile::getAttachedData(uint64_t Index) const {
  if (Index >= Attached.size())
    return imageParseError(".NOS attached index out of bounds");
  const nos_attached &A = Attached[Index];
  return ArrayRef<uint8_t>(base() + A.offset, static_cast<size_t>(A.bytes));
}

uint64_t NOSImageFile::getSymbolSize(DataRefImpl Symb) const { return 0; }

StringRef NOSImageFile::getSymbolShape(DataRefImpl Symb) const {
  uint64_t Idx = getNOSDataRefIndex(Symb);
  if (Idx >= ImageSymbols.size())
    return {};
  return ImageSymbols[Idx].Shape;
}

int64_t NOSImageFile::getRelocationAddend(DataRefImpl Rel) const { return 0; }

bool NOSImageFile::isSectionWritable(DataRefImpl Sec) const {
  uint64_t Kind = Regions[getNOSDataRefIndex(Sec)].kind;
  return Kind == NOS_REGION_DATA || Kind == NOS_REGION_DATA_BOUND ||
         Kind == NOS_REGION_ZERO;
}

bool NOSImageFile::isSectionExecutable(DataRefImpl Sec) const {
  return Regions[getNOSDataRefIndex(Sec)].kind == NOS_REGION_CODE;
}

Expected<std::vector<nos_obj_unwind>> NOSImageFile::getUnwindTable() const {
  std::vector<nos_obj_unwind> Result;
  Result.reserve(UnwindEntries.size());
  for (const nos_unwind &U : UnwindEntries) {
    if (U.frame_desc >= UnwindDescs.size())
      return imageParseError(
          ".NOS UNWIND frame_desc out of UNWIND_DESCS bounds");
    const nos_unwind_frame &F = UnwindDescs[U.frame_desc];
    nos_obj_unwind Rec{};
    Rec.start = U.start;
    Rec.length = U.length;
    Rec.frame = F.frame;
    for (unsigned R = 0; R < NOS_UNWIND_SAVED; ++R)
      Rec.saved[R] = F.saved[R];
    Rec.scope = U.scope;
    Result.push_back(Rec);
  }
  return Result;
}

Expected<uint64_t> NOSImageFile::getStartAddress() const { return Head.entry; }

// --- SymbolicFile / ObjectFile overrides ---

void NOSImageFile::moveSymbolNext(DataRefImpl &Symb) const {
  Symb = makeNOSDataRef(getNOSDataRefIndex(Symb) + 1);
}

Expected<StringRef> NOSImageFile::getSymbolName(DataRefImpl Symb) const {
  return ImageSymbols[getNOSDataRefIndex(Symb)].Name;
}

Expected<uint64_t> NOSImageFile::getSymbolAddress(DataRefImpl Symb) const {
  return ImageSymbols[getNOSDataRefIndex(Symb)].Address;
}

uint64_t NOSImageFile::getSymbolValueImpl(DataRefImpl Symb) const {
  return ImageSymbols[getNOSDataRefIndex(Symb)].Address;
}

Expected<uint32_t> NOSImageFile::getSymbolFlags(DataRefImpl Symb) const {
  return ImageSymbols[getNOSDataRefIndex(Symb)].Flags;
}

Expected<SymbolRef::Type> NOSImageFile::getSymbolType(DataRefImpl Symb) const {
  return ImageSymbols[getNOSDataRefIndex(Symb)].Type;
}

Expected<section_iterator>
NOSImageFile::getSymbolSection(DataRefImpl Symb) const {
  uint64_t RegIdx = ImageSymbols[getNOSDataRefIndex(Symb)].RegionIndex;
  if (RegIdx == NOS_NO_INDEX || RegIdx >= Regions.size())
    return section_end();
  return section_iterator(SectionRef(makeNOSDataRef(RegIdx), this));
}

basic_symbol_iterator NOSImageFile::symbol_begin() const {
  return basic_symbol_iterator(BasicSymbolRef(makeNOSDataRef(0), this));
}

basic_symbol_iterator NOSImageFile::symbol_end() const {
  return basic_symbol_iterator(
      BasicSymbolRef(makeNOSDataRef(ImageSymbols.size()), this));
}

void NOSImageFile::moveSectionNext(DataRefImpl &Sec) const {
  Sec = makeNOSDataRef(getNOSDataRefIndex(Sec) + 1);
}

Expected<StringRef> NOSImageFile::getSectionName(DataRefImpl Sec) const {
  return getNOSRegionKindName(Regions[getNOSDataRefIndex(Sec)].kind);
}

uint64_t NOSImageFile::getSectionAddress(DataRefImpl Sec) const {
  return Regions[getNOSDataRefIndex(Sec)].offset;
}

uint64_t NOSImageFile::getSectionIndex(DataRefImpl Sec) const {
  return getNOSDataRefIndex(Sec);
}

uint64_t NOSImageFile::getSectionSize(DataRefImpl Sec) const {
  return Regions[getNOSDataRefIndex(Sec)].bytes;
}

Expected<ArrayRef<uint8_t>>
NOSImageFile::getSectionContents(DataRefImpl Sec) const {
  const nos_region &R = Regions[getNOSDataRefIndex(Sec)];
  if (R.kind == NOS_REGION_ZERO || R.bytes == 0)
    return ArrayRef<uint8_t>();
  return ArrayRef<uint8_t>(base() + R.offset, static_cast<size_t>(R.bytes));
}

uint64_t NOSImageFile::getSectionAlignment(DataRefImpl Sec) const {
  return Head.page_bytes;
}

bool NOSImageFile::isSectionText(DataRefImpl Sec) const {
  return Regions[getNOSDataRefIndex(Sec)].kind == NOS_REGION_CODE;
}

bool NOSImageFile::isSectionData(DataRefImpl Sec) const {
  uint64_t Kind = Regions[getNOSDataRefIndex(Sec)].kind;
  return Kind == NOS_REGION_CONSTANT || Kind == NOS_REGION_BOUND ||
         Kind == NOS_REGION_DATA || Kind == NOS_REGION_DATA_BOUND;
}

bool NOSImageFile::isSectionBSS(DataRefImpl Sec) const {
  return Regions[getNOSDataRefIndex(Sec)].kind == NOS_REGION_ZERO;
}

bool NOSImageFile::isSectionVirtual(DataRefImpl Sec) const {
  return isSectionBSS(Sec);
}

bool NOSImageFile::isBerkeleyText(DataRefImpl Sec) const {
  uint64_t Kind = Regions[getNOSDataRefIndex(Sec)].kind;
  return Kind == NOS_REGION_CODE || Kind == NOS_REGION_CONSTANT ||
         Kind == NOS_REGION_BOUND;
}

bool NOSImageFile::isBerkeleyData(DataRefImpl Sec) const {
  uint64_t Kind = Regions[getNOSDataRefIndex(Sec)].kind;
  return Kind == NOS_REGION_DATA || Kind == NOS_REGION_DATA_BOUND;
}

relocation_iterator NOSImageFile::section_rel_begin(DataRefImpl Sec) const {
  return relocation_iterator(RelocationRef(makeNOSDataRef(0), this));
}

relocation_iterator NOSImageFile::section_rel_end(DataRefImpl Sec) const {
  return relocation_iterator(RelocationRef(makeNOSDataRef(0), this));
}

section_iterator NOSImageFile::section_begin() const {
  return section_iterator(SectionRef(makeNOSDataRef(0), this));
}

section_iterator NOSImageFile::section_end() const {
  return section_iterator(SectionRef(makeNOSDataRef(Regions.size()), this));
}

void NOSImageFile::moveRelocationNext(DataRefImpl &Rel) const {
  Rel = makeNOSDataRef(getNOSDataRefIndex(Rel) + 1);
}

uint64_t NOSImageFile::getRelocationOffset(DataRefImpl Rel) const { return 0; }

symbol_iterator NOSImageFile::getRelocationSymbol(DataRefImpl Rel) const {
  return symbol_end();
}

uint64_t NOSImageFile::getRelocationType(DataRefImpl Rel) const { return 0; }

void NOSImageFile::getRelocationTypeName(
    DataRefImpl Rel, SmallVectorImpl<char> &Result) const {}
