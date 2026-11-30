//===- NOSObjectFile.cpp - Nocturne 64-bit .NOBJ object reader ------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/Object/NOS.h"
#include "llvm/Object/Error.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;
using namespace llvm::object;

static Error parseError(Twine Msg) {
  return make_error<GenericBinaryError>(Msg, object_error::parse_failed);
}

static uint64_t getRelocWidth(uint64_t Kind) {
  switch (Kind) {
  case NOS_RELOC_ABSOLUTE64:
  case NOS_RELOC_RELATIVE64:
  case NOS_RELOC_IMAGE64:
  case NOS_RELOC_THREAD64:
    return 8;
  case NOS_RELOC_RELATIVE32:
  case NOS_RELOC_THREAD32:
  case NOS_RELOC_IMPORT_RELATIVE32:
  case NOS_RELOC_THREAD_INDEX_RELATIVE32:
  case NOS_RELOC_THREAD_DIRECT32:
    return 4;
  default:
    return 0;
  }
}

NOSObjectFile::NOSObjectFile(MemoryBufferRef Source, Error &Err)
    : NOSObjectFileBase(ID_NOSObject, Source) {
  ErrorAsOutParameter ErrAsOutParam(Err);

  const uint8_t *Buf = base();
  const uint64_t FileSize = Data.getBufferSize();

  if (FileSize < sizeof(nos_object_head)) {
    Err = parseError(".NOBJ file is smaller than nos_object_head");
    return;
  }

  Head = readNOSStruct<nos_object_head>(Buf);
  if (Head.magic != NOS_MAGIC_U64) {
    Err = parseError(".NOBJ invalid magic");
    return;
  }
  if (Head.kind != NOS_KIND_OBJECT) {
    Err = parseError(".NOBJ header kind is not NOS_KIND_OBJECT");
    return;
  }
  if (Head.machine != NOS_MACHINE_X86_64) {
    Err = parseError(".NOBJ unsupported machine");
    return;
  }
  if (Head.head_bytes < sizeof(nos_object_head) || Head.head_bytes > FileSize) {
    Err = parseError(".NOBJ invalid head_bytes");
    return;
  }
  if (Head.unit_count == 0) {
    Err = parseError(".NOBJ unit_count must be at least 1");
    return;
  }

  if (!checkNOSArrayRange(FileSize, Head.features, Head.feature_count,
                          sizeof(uint64_t), sizeof(uint64_t))) {
    Err = parseError(".NOBJ features array out of bounds");
    return;
  }
  Features.reserve(Head.feature_count);
  for (uint64_t I = 0; I < Head.feature_count; ++I) {
    Features.push_back(
        support::endian::read64le(Buf + Head.features + I * sizeof(uint64_t)));
  }

  if (!checkNOSRange(FileSize, Head.strings, Head.strings_bytes)) {
    Err = parseError(".NOBJ string table out of bounds");
    return;
  }
  Strings = StringRef(reinterpret_cast<const char *>(Buf + Head.strings),
                      static_cast<size_t>(Head.strings_bytes));

  if ((Head.shapes & 7) != 0 || (Head.shapes_bytes & 7) != 0 ||
      !checkNOSRange(FileSize, Head.shapes, Head.shapes_bytes)) {
    Err = parseError(".NOBJ shape pool out of bounds or unaligned");
    return;
  }
  Shapes = StringRef(reinterpret_cast<const char *>(Buf + Head.shapes),
                     static_cast<size_t>(Head.shapes_bytes));

  if (!checkNOSArrayRange(FileSize, Head.chunks, Head.chunk_count,
                          Head.chunk_bytes, sizeof(nos_chunk))) {
    Err = parseError(".NOBJ chunk table out of bounds");
    return;
  }
  if (!checkNOSArrayRange(FileSize, Head.symbols, Head.symbol_count,
                          Head.symbol_bytes, sizeof(nos_symbol))) {
    Err = parseError(".NOBJ symbol table out of bounds");
    return;
  }
  if (!checkNOSArrayRange(FileSize, Head.relocations, Head.relocation_count,
                          Head.relocation_bytes, sizeof(nos_relocation))) {
    Err = parseError(".NOBJ relocation table out of bounds");
    return;
  }
  if (!checkNOSArrayRange(FileSize, Head.imports, Head.import_count,
                          Head.import_bytes, sizeof(nos_obj_import))) {
    Err = parseError(".NOBJ import table out of bounds");
    return;
  }

  Imports.reserve(Head.import_count);
  for (uint64_t I = 0; I < Head.import_count; ++I) {
    nos_obj_import Imp =
        readNOSStruct<nos_obj_import>(Buf + Head.imports + I * Head.import_bytes);
    if (!checkNOSRange(Strings.size(), Imp.library, Imp.library_bytes)) {
      Err = parseError(".NOBJ import library name out of bounds");
      return;
    }
    Imports.push_back(Imp);
  }

  Relocations.reserve(Head.relocation_count);
  for (uint64_t I = 0; I < Head.relocation_count; ++I) {
    nos_relocation Rel = readNOSStruct<nos_relocation>(
        Buf + Head.relocations + I * Head.relocation_bytes);
    if (getRelocWidth(Rel.kind) == 0) {
      Err = parseError(".NOBJ unknown relocation kind");
      return;
    }
    bool NoSymbol = (Rel.kind == NOS_RELOC_THREAD_INDEX_RELATIVE32);
    if (NoSymbol) {
      if (Rel.symbol != NOS_NO_INDEX) {
        Err = parseError(
            ".NOBJ THREAD_INDEX_RELATIVE32 must have NOS_NO_INDEX symbol");
        return;
      }
    } else if (Rel.symbol >= Head.symbol_count) {
      Err = parseError(".NOBJ relocation symbol index out of bounds");
      return;
    }
    Relocations.push_back(Rel);
  }

  Chunks.reserve(Head.chunk_count);
  for (uint64_t I = 0; I < Head.chunk_count; ++I) {
    nos_chunk C =
        readNOSStruct<nos_chunk>(Buf + Head.chunks + I * Head.chunk_bytes);
    if (C.kind < NOS_CHUNK_CODE || C.kind > NOS_CHUNK_ATTACHED) {
      Err = parseError(".NOBJ unknown chunk kind");
      return;
    }
    if (C.unit >= Head.unit_count) {
      Err = parseError(".NOBJ chunk unit index out of bounds");
      return;
    }
    if (C.align == 0 || !isPowerOf2_64(C.align)) {
      Err = parseError(".NOBJ chunk alignment must be a power of 2");
      return;
    }
    bool IsZero = (C.kind == NOS_CHUNK_ZERO || C.kind == NOS_CHUNK_THREAD_ZERO);
    if (IsZero) {
      if (C.data_offset != 0) {
        Err = parseError(".NOBJ ZERO/THREAD_ZERO chunk must have data_offset 0");
        return;
      }
      if (C.reloc_count != 0) {
        Err = parseError(".NOBJ ZERO/THREAD_ZERO chunk cannot have relocations");
        return;
      }
    } else {
      if (!checkNOSRange(FileSize, C.data_offset, C.bytes)) {
        Err = parseError(".NOBJ chunk payload out of bounds");
        return;
      }
    }
    if (!checkNOSRange(Head.relocation_count, C.reloc_first, C.reloc_count)) {
      Err = parseError(".NOBJ chunk relocation slice out of bounds");
      return;
    }
    if (!checkNOSRange(Strings.size(), C.name, C.name_bytes)) {
      Err = parseError(".NOBJ chunk name out of bounds");
      return;
    }
    for (uint64_t R = 0; R < C.reloc_count; ++R) {
      const nos_relocation &Rel = Relocations[C.reloc_first + R];
      uint64_t Width = getRelocWidth(Rel.kind);
      if (!checkNOSRange(C.bytes, Rel.offset, Width)) {
        Err = parseError(".NOBJ relocation offset out of chunk bounds");
        return;
      }
    }
    Chunks.push_back(C);
  }

  Symbols.reserve(Head.symbol_count);
  for (uint64_t I = 0; I < Head.symbol_count; ++I) {
    nos_symbol Sym =
        readNOSStruct<nos_symbol>(Buf + Head.symbols + I * Head.symbol_bytes);
    if (!checkNOSRange(Strings.size(), Sym.name, Sym.name_bytes)) {
      Err = parseError(".NOBJ symbol name out of bounds");
      return;
    }
    if ((Sym.shape & 7) != 0 || (Sym.shape_bytes & 7) != 0 ||
        !checkNOSRange(Shapes.size(), Sym.shape, Sym.shape_bytes)) {
      Err = parseError(".NOBJ symbol shape out of SHAPES bounds or unaligned");
      return;
    }
    if (Sym.scope != NOS_SCOPE_LOCAL && Sym.scope != NOS_SCOPE_IMAGE) {
      Err = parseError(".NOBJ invalid symbol scope");
      return;
    }
    if (Sym.flags & NOS_SYM_DEFINED) {
      if (Sym.chunk >= Chunks.size()) {
        Err = parseError(".NOBJ defined symbol chunk index out of bounds");
        return;
      }
      if (!checkNOSRange(Chunks[Sym.chunk].bytes, Sym.offset, Sym.size)) {
        Err = parseError(".NOBJ defined symbol offset/size out of chunk bounds");
        return;
      }
    } else if (Sym.chunk != NOS_NO_INDEX) {
      Err = parseError(".NOBJ undefined symbol must have NOS_NO_INDEX chunk");
      return;
    }
    if (Sym.flags & NOS_SYM_IMPORT) {
      if (Sym.import_index >= Imports.size()) {
        Err = parseError(".NOBJ imported symbol import_index out of bounds");
        return;
      }
    } else if (Sym.import_index != NOS_NO_INDEX) {
      Err = parseError(
          ".NOBJ non-imported symbol must have NOS_NO_INDEX import_index");
      return;
    }
    Symbols.push_back(Sym);
  }
}

Expected<std::unique_ptr<NOSObjectFile>>
NOSObjectFile::create(MemoryBufferRef Source) {
  Error Err = Error::success();
  std::unique_ptr<NOSObjectFile> Obj(new NOSObjectFile(Source, Err));
  if (Err)
    return std::move(Err);
  return std::move(Obj);
}

StringRef NOSObjectFile::getNOSChunkName(uint64_t Index) const {
  const nos_chunk &C = Chunks[Index];
  if (C.kind == NOS_CHUNK_ATTACHED && C.name_bytes > 0)
    return Strings.substr(static_cast<size_t>(C.name),
                          static_cast<size_t>(C.name_bytes));
  return getNOSChunkKindName(C.kind);
}

ArrayRef<uint8_t> NOSObjectFile::getNOSChunkData(uint64_t Index) const {
  const nos_chunk &C = Chunks[Index];
  if (C.kind == NOS_CHUNK_ZERO || C.kind == NOS_CHUNK_THREAD_ZERO ||
      C.bytes == 0)
    return {};
  return ArrayRef<uint8_t>(base() + C.data_offset, static_cast<size_t>(C.bytes));
}

StringRef NOSObjectFile::getNOSSymbolName(uint64_t Index) const {
  const nos_symbol &S = Symbols[Index];
  return Strings.substr(static_cast<size_t>(S.name),
                        static_cast<size_t>(S.name_bytes));
}

StringRef NOSObjectFile::getNOSSymbolShape(uint64_t Index) const {
  const nos_symbol &S = Symbols[Index];
  if (S.shape_bytes == 0)
    return {};
  return Shapes.substr(static_cast<size_t>(S.shape),
                       static_cast<size_t>(S.shape_bytes));
}

ArrayRef<nos_relocation>
NOSObjectFile::getNOSChunkRelocations(uint64_t ChunkIndex) const {
  const nos_chunk &C = Chunks[ChunkIndex];
  if (C.reloc_count == 0)
    return {};
  return ArrayRef<nos_relocation>(Relocations.data() + C.reloc_first,
                                  static_cast<size_t>(C.reloc_count));
}

StringRef NOSObjectFile::getNOSImportLibrary(uint64_t Index) const {
  const nos_obj_import &Imp = Imports[Index];
  return Strings.substr(static_cast<size_t>(Imp.library),
                        static_cast<size_t>(Imp.library_bytes));
}

uint64_t NOSObjectFile::getSymbolSize(DataRefImpl Symb) const {
  uint64_t Idx = getNOSDataRefIndex(Symb);
  if (Idx >= Symbols.size())
    return 0;
  return Symbols[Idx].size;
}

StringRef NOSObjectFile::getSymbolShape(DataRefImpl Symb) const {
  uint64_t Idx = getNOSDataRefIndex(Symb);
  if (Idx >= Symbols.size())
    return {};
  return getNOSSymbolShape(Idx);
}

int64_t NOSObjectFile::getRelocationAddend(DataRefImpl Rel) const {
  uint64_t Idx = getNOSDataRefIndex(Rel);
  if (Idx >= Relocations.size())
    return 0;
  return static_cast<int64_t>(Relocations[Idx].addend);
}

bool NOSObjectFile::isSectionWritable(DataRefImpl Sec) const {
  uint64_t Kind = Chunks[getNOSDataRefIndex(Sec)].kind;
  return Kind == NOS_CHUNK_DATA || Kind == NOS_CHUNK_ZERO ||
         Kind == NOS_CHUNK_THREAD_DATA || Kind == NOS_CHUNK_THREAD_ZERO;
}

bool NOSObjectFile::isSectionExecutable(DataRefImpl Sec) const {
  return Chunks[getNOSDataRefIndex(Sec)].kind == NOS_CHUNK_CODE;
}

Expected<std::vector<nos_obj_unwind>> NOSObjectFile::getUnwindTable() const {
  std::vector<nos_obj_unwind> Result;
  for (uint64_t I = 0; I < Chunks.size(); ++I) {
    const nos_chunk &C = Chunks[I];
    if (C.kind != NOS_CHUNK_UNWIND)
      continue;
    if (C.bytes % sizeof(nos_obj_unwind) != 0)
      return parseError(".NOBJ UNWIND chunk size is not a multiple of 80 bytes");
    ArrayRef<uint8_t> Data = getNOSChunkData(I);
    uint64_t Count = C.bytes / sizeof(nos_obj_unwind);
    Result.reserve(Result.size() + static_cast<size_t>(Count));
    for (uint64_t K = 0; K < Count; ++K)
      Result.push_back(readNOSStruct<nos_obj_unwind>(
          Data.data() + K * sizeof(nos_obj_unwind)));
  }
  return Result;
}

// --- SymbolicFile / ObjectFile overrides ---

void NOSObjectFile::moveSymbolNext(DataRefImpl &Symb) const {
  Symb = makeNOSDataRef(getNOSDataRefIndex(Symb) + 1);
}

Expected<StringRef> NOSObjectFile::getSymbolName(DataRefImpl Symb) const {
  return getNOSSymbolName(getNOSDataRefIndex(Symb));
}

Expected<uint64_t> NOSObjectFile::getSymbolAddress(DataRefImpl Symb) const {
  const nos_symbol &S = Symbols[getNOSDataRefIndex(Symb)];
  if (!(S.flags & NOS_SYM_DEFINED))
    return 0;
  return S.offset;
}

uint64_t NOSObjectFile::getSymbolValueImpl(DataRefImpl Symb) const {
  const nos_symbol &S = Symbols[getNOSDataRefIndex(Symb)];
  if (!(S.flags & NOS_SYM_DEFINED))
    return 0;
  return S.offset;
}

Expected<uint32_t> NOSObjectFile::getSymbolFlags(DataRefImpl Symb) const {
  const nos_symbol &S = Symbols[getNOSDataRefIndex(Symb)];
  uint32_t Flags = SymbolRef::SF_None;
  if (!(S.flags & NOS_SYM_DEFINED))
    Flags |= SymbolRef::SF_Undefined;
  if (S.scope == NOS_SCOPE_IMAGE)
    Flags |= SymbolRef::SF_Global;
  if (S.flags & NOS_SYM_EXPORT)
    Flags |= SymbolRef::SF_Exported;
  if (S.flags & NOS_SYM_REPEATABLE)
    Flags |= SymbolRef::SF_Weak;
  if ((S.flags & NOS_SYM_IMPORT) &&
      (Imports[S.import_index].flags & NOS_IMPORT_OPTIONAL))
    Flags |= SymbolRef::SF_Weak;
  if ((S.flags & NOS_SYM_DEFINED) && S.scope == NOS_SCOPE_IMAGE &&
      !(S.flags & NOS_SYM_EXPORT))
    Flags |= SymbolRef::SF_Hidden;
  return Flags;
}

Expected<SymbolRef::Type> NOSObjectFile::getSymbolType(DataRefImpl Symb) const {
  const nos_symbol &S = Symbols[getNOSDataRefIndex(Symb)];
  if (S.flags & NOS_SYM_FUNCTION)
    return SymbolRef::ST_Function;
  if (S.flags & NOS_SYM_DEFINED)
    return SymbolRef::ST_Data;
  return SymbolRef::ST_Unknown;
}

Expected<section_iterator>
NOSObjectFile::getSymbolSection(DataRefImpl Symb) const {
  const nos_symbol &S = Symbols[getNOSDataRefIndex(Symb)];
  if (!(S.flags & NOS_SYM_DEFINED))
    return section_end();
  return section_iterator(SectionRef(makeNOSDataRef(S.chunk), this));
}

basic_symbol_iterator NOSObjectFile::symbol_begin() const {
  return basic_symbol_iterator(BasicSymbolRef(makeNOSDataRef(0), this));
}

basic_symbol_iterator NOSObjectFile::symbol_end() const {
  return basic_symbol_iterator(
      BasicSymbolRef(makeNOSDataRef(Symbols.size()), this));
}

void NOSObjectFile::moveSectionNext(DataRefImpl &Sec) const {
  Sec = makeNOSDataRef(getNOSDataRefIndex(Sec) + 1);
}

Expected<StringRef> NOSObjectFile::getSectionName(DataRefImpl Sec) const {
  return getNOSChunkName(getNOSDataRefIndex(Sec));
}

uint64_t NOSObjectFile::getSectionAddress(DataRefImpl Sec) const { return 0; }

uint64_t NOSObjectFile::getSectionIndex(DataRefImpl Sec) const {
  return getNOSDataRefIndex(Sec);
}

uint64_t NOSObjectFile::getSectionSize(DataRefImpl Sec) const {
  return Chunks[getNOSDataRefIndex(Sec)].bytes;
}

Expected<ArrayRef<uint8_t>>
NOSObjectFile::getSectionContents(DataRefImpl Sec) const {
  return getNOSChunkData(getNOSDataRefIndex(Sec));
}

uint64_t NOSObjectFile::getSectionAlignment(DataRefImpl Sec) const {
  return Chunks[getNOSDataRefIndex(Sec)].align;
}

bool NOSObjectFile::isSectionText(DataRefImpl Sec) const {
  return Chunks[getNOSDataRefIndex(Sec)].kind == NOS_CHUNK_CODE;
}

bool NOSObjectFile::isSectionData(DataRefImpl Sec) const {
  uint64_t Kind = Chunks[getNOSDataRefIndex(Sec)].kind;
  return Kind == NOS_CHUNK_CONSTANT || Kind == NOS_CHUNK_DATA ||
         Kind == NOS_CHUNK_THREAD_DATA || Kind == NOS_CHUNK_CONSTRUCTORS ||
         Kind == NOS_CHUNK_UNWIND;
}

bool NOSObjectFile::isSectionBSS(DataRefImpl Sec) const {
  uint64_t Kind = Chunks[getNOSDataRefIndex(Sec)].kind;
  return Kind == NOS_CHUNK_ZERO || Kind == NOS_CHUNK_THREAD_ZERO;
}

bool NOSObjectFile::isSectionVirtual(DataRefImpl Sec) const {
  return isSectionBSS(Sec);
}

bool NOSObjectFile::isBerkeleyText(DataRefImpl Sec) const {
  uint64_t Kind = Chunks[getNOSDataRefIndex(Sec)].kind;
  return Kind == NOS_CHUNK_CODE || Kind == NOS_CHUNK_CONSTANT ||
         Kind == NOS_CHUNK_UNWIND;
}

bool NOSObjectFile::isBerkeleyData(DataRefImpl Sec) const {
  uint64_t Kind = Chunks[getNOSDataRefIndex(Sec)].kind;
  return Kind == NOS_CHUNK_DATA || Kind == NOS_CHUNK_THREAD_DATA ||
         Kind == NOS_CHUNK_CONSTRUCTORS;
}

relocation_iterator NOSObjectFile::section_rel_begin(DataRefImpl Sec) const {
  const nos_chunk &C = Chunks[getNOSDataRefIndex(Sec)];
  return relocation_iterator(
      RelocationRef(makeNOSDataRef(C.reloc_first), this));
}

relocation_iterator NOSObjectFile::section_rel_end(DataRefImpl Sec) const {
  const nos_chunk &C = Chunks[getNOSDataRefIndex(Sec)];
  return relocation_iterator(
      RelocationRef(makeNOSDataRef(C.reloc_first + C.reloc_count), this));
}

section_iterator NOSObjectFile::section_begin() const {
  return section_iterator(SectionRef(makeNOSDataRef(0), this));
}

section_iterator NOSObjectFile::section_end() const {
  return section_iterator(SectionRef(makeNOSDataRef(Chunks.size()), this));
}

void NOSObjectFile::moveRelocationNext(DataRefImpl &Rel) const {
  Rel = makeNOSDataRef(getNOSDataRefIndex(Rel) + 1);
}

uint64_t NOSObjectFile::getRelocationOffset(DataRefImpl Rel) const {
  return Relocations[getNOSDataRefIndex(Rel)].offset;
}

symbol_iterator NOSObjectFile::getRelocationSymbol(DataRefImpl Rel) const {
  uint64_t SymIdx = Relocations[getNOSDataRefIndex(Rel)].symbol;
  if (SymIdx == NOS_NO_INDEX || SymIdx >= Symbols.size())
    return symbol_end();
  return symbol_iterator(SymbolRef(makeNOSDataRef(SymIdx), this));
}

uint64_t NOSObjectFile::getRelocationType(DataRefImpl Rel) const {
  return Relocations[getNOSDataRefIndex(Rel)].kind;
}

void NOSObjectFile::getRelocationTypeName(
    DataRefImpl Rel, SmallVectorImpl<char> &Result) const {
  StringRef Name = getNOSRelocationTypeName(getRelocationType(Rel));
  Result.append(Name.begin(), Name.end());
}
