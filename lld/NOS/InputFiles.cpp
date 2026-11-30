//===- InputFiles.cpp -------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "InputFiles.h"
#include "lld/Common/ErrorHandler.h"
#include "lld/Common/Memory.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/MemoryBuffer.h"
#include <cstring>

using namespace llvm;
using namespace llvm::support::endian;

namespace lld::nos {

namespace {

template <typename T> T readNosStruct(const uint8_t *p) {
  static_assert(sizeof(T) % 8 == 0, "NOS struct must be a multiple of 8 bytes");
  uint64_t words[sizeof(T) / 8];
  for (size_t i = 0; i < sizeof(T) / 8; ++i)
    words[i] = read64le(p + i * 8);
  T out{};
  std::memcpy(&out, words, sizeof(T));
  return out;
}

bool checkRange(uint64_t offset, uint64_t bytes, uint64_t total) {
  uint64_t end = 0;
  return checkedAdd(offset, bytes, end) && end <= total;
}

bool checkArrayRange(uint64_t offset, uint64_t count, uint64_t stride,
                     uint64_t minStride, uint64_t total) {
  if (count == 0)
    return true;
  if (stride < minStride)
    return false;
  uint64_t bytes = 0;
  if (!checkedMul(count, stride, bytes))
    return false;
  return checkRange(offset, bytes, total);
}

bool isKnownTableKind(uint64_t kind) {
  return kind >= NOS_TABLE_STRINGS && kind <= NOS_TABLE_KERNEL;
}

bool isValidChunkKind(uint64_t kind) {
  return kind >= NOS_CHUNK_CODE && kind <= NOS_CHUNK_ATTACHED;
}

} // namespace

uint64_t relocWidth(uint64_t kind) {
  switch (kind) {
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

bool ObjectFile::parse() {
  const uint8_t *buf = reinterpret_cast<const uint8_t *>(mb.getBufferStart());
  const uint64_t fileSize = static_cast<uint64_t>(mb.getBufferSize());

  if (fileSize < sizeof(nos_object_head)) {
    error(path + ": truncated .NOBJ header");
    return false;
  }

  nos_object_head head = readNosStruct<nos_object_head>(buf);
  if (head.magic != NOS_MAGIC_U64) {
    error(path + ": invalid NOS magic");
    return false;
  }
  if (head.kind != NOS_KIND_OBJECT) {
    error(path + ": expected object file (.NOBJ), got kind " +
          Twine(head.kind));
    return false;
  }
  if (head.machine != NOS_MACHINE_X86_64) {
    error(path + ": unsupported machine " + Twine(head.machine));
    return false;
  }
  if (head.head_bytes < sizeof(nos_object_head) || head.head_bytes > fileSize) {
    error(path + ": invalid object head_bytes");
    return false;
  }
  if (head.unit_count == 0 ||
      (head.unit_count > 1 && head.unit_count > fileSize)) {
    error(path + ": invalid unit_count " + Twine(head.unit_count));
    return false;
  }

  if (!checkArrayRange(head.features, head.feature_count, sizeof(uint64_t),
                       sizeof(uint64_t), fileSize)) {
    error(path + ": features table out of bounds");
    return false;
  }
  if (!checkRange(head.strings, head.strings_bytes, fileSize)) {
    error(path + ": strings pool out of bounds");
    return false;
  }
  if ((head.shapes & 7) != 0 || (head.shapes_bytes & 7) != 0 ||
      !checkRange(head.shapes, head.shapes_bytes, fileSize)) {
    error(path + ": shapes pool out of bounds or unaligned");
    return false;
  }
  if (!checkArrayRange(head.chunks, head.chunk_count, head.chunk_bytes,
                       sizeof(nos_chunk), fileSize)) {
    error(path + ": chunks table out of bounds");
    return false;
  }
  if (!checkArrayRange(head.symbols, head.symbol_count, head.symbol_bytes,
                       sizeof(nos_symbol), fileSize)) {
    error(path + ": symbols table out of bounds");
    return false;
  }
  if (!checkArrayRange(head.relocations, head.relocation_count,
                       head.relocation_bytes, sizeof(nos_relocation),
                       fileSize)) {
    error(path + ": relocations table out of bounds");
    return false;
  }
  if (!checkArrayRange(head.imports, head.import_count, head.import_bytes,
                       sizeof(nos_obj_import), fileSize)) {
    error(path + ": imports table out of bounds");
    return false;
  }

  unitCount = head.unit_count;
  strings = StringRef(reinterpret_cast<const char *>(buf + head.strings),
                      static_cast<size_t>(head.strings_bytes));
  shapes = StringRef(reinterpret_cast<const char *>(buf + head.shapes),
                     static_cast<size_t>(head.shapes_bytes));

  // Parse CPU feature list.
  features.reserve(static_cast<size_t>(head.feature_count));
  for (uint64_t i = 0; i < head.feature_count; ++i)
    features.push_back(read64le(buf + head.features + i * sizeof(uint64_t)));

  // Parse imports.
  rawImports.reserve(static_cast<size_t>(head.import_count));
  for (uint64_t i = 0; i < head.import_count; ++i) {
    nos_obj_import raw =
        readNosStruct<nos_obj_import>(buf + head.imports + i * head.import_bytes);
    if (!checkRange(raw.library, raw.library_bytes, head.strings_bytes)) {
      error(path + ": import[" + Twine(i) + "] library string out of bounds");
      return false;
    }
    if (raw.library_bytes == 0) {
      error(path + ": import[" + Twine(i) + "] has empty library name");
      return false;
    }
    if (raw.flags & ~NOS_IMPORT_OPTIONAL) {
      error(path + ": import[" + Twine(i) + "] has unknown flags");
      return false;
    }
    ObjImport imp;
    imp.library = strings.slice(static_cast<size_t>(raw.library),
                                static_cast<size_t>(raw.library + raw.library_bytes));
    imp.flags = raw.flags;
    rawImports.push_back(imp);
  }

  // Parse relocations.
  relocations.reserve(static_cast<size_t>(head.relocation_count));
  for (uint64_t i = 0; i < head.relocation_count; ++i) {
    relocations.push_back(readNosStruct<nos_relocation>(
        buf + head.relocations + i * head.relocation_bytes));
  }

  // Parse chunks.
  chunks.resize(static_cast<size_t>(head.chunk_count));
  unitChunks.resize(static_cast<size_t>(unitCount));
  unitLive.assign(static_cast<size_t>(unitCount), false);

  for (uint64_t i = 0; i < head.chunk_count; ++i) {
    nos_chunk raw =
        readNosStruct<nos_chunk>(buf + head.chunks + i * head.chunk_bytes);
    if (!isValidChunkKind(raw.kind)) {
      error(path + ": chunk[" + Twine(i) + "] has invalid kind " +
            Twine(raw.kind));
      return false;
    }
    if (raw.unit >= unitCount) {
      error(path + ": chunk[" + Twine(i) + "] unit " + Twine(raw.unit) +
            " out of range");
      return false;
    }
    if (!isPowerOfTwo(raw.align)) {
      error(path + ": chunk[" + Twine(i) + "] align " + Twine(raw.align) +
            " is not a power of two");
      return false;
    }
    if (!checkRange(raw.reloc_first, raw.reloc_count, head.relocation_count)) {
      error(path + ": chunk[" + Twine(i) + "] relocations out of bounds");
      return false;
    }
    if (!checkRange(raw.name, raw.name_bytes, head.strings_bytes)) {
      error(path + ": chunk[" + Twine(i) + "] name out of bounds");
      return false;
    }

    InputChunk &c = chunks[static_cast<size_t>(i)];
    c.file = this;
    c.index = i;
    c.kind = raw.kind;
    c.flags = raw.flags;
    c.unit = raw.unit;
    c.align = raw.align;
    c.size = raw.bytes;
    c.name = strings.slice(static_cast<size_t>(raw.name),
                           static_cast<size_t>(raw.name + raw.name_bytes));

    const bool isZero =
        (raw.kind == NOS_CHUNK_ZERO || raw.kind == NOS_CHUNK_THREAD_ZERO);
    if (isZero) {
      if (raw.reloc_count != 0) {
        error(path + ": zero-filled chunk[" + Twine(i) +
              "] cannot have relocations");
        return false;
      }
      c.data = {};
    } else {
      if (!checkRange(raw.data_offset, raw.bytes, fileSize)) {
        error(path + ": chunk[" + Twine(i) + "] data out of bounds");
        return false;
      }
      c.data = ArrayRef<uint8_t>(buf + raw.data_offset,
                                 static_cast<size_t>(raw.bytes));
    }

    if (raw.reloc_count > 0) {
      c.relocs = ArrayRef<nos_relocation>(
          relocations.data() + static_cast<size_t>(raw.reloc_first),
          static_cast<size_t>(raw.reloc_count));
    }

    // Validate relocations belonging to this chunk.
    for (uint64_t rIdx = 0; rIdx < raw.reloc_count; ++rIdx) {
      const nos_relocation &r = c.relocs[static_cast<size_t>(rIdx)];
      uint64_t w = relocWidth(r.kind);
      if (w == 0) {
        error(path + ": chunk[" + Twine(i) + "] reloc[" + Twine(rIdx) +
              "] has unknown kind " + Twine(r.kind));
        return false;
      }
      if (!checkRange(r.offset, w, raw.bytes)) {
        error(path + ": chunk[" + Twine(i) + "] reloc[" + Twine(rIdx) +
              "] offset out of chunk bounds");
        return false;
      }
      if (r.kind == NOS_RELOC_THREAD_INDEX_RELATIVE32) {
        if (r.symbol != NOS_NO_INDEX) {
          error(path + ": chunk[" + Twine(i) + "] reloc[" + Twine(rIdx) +
                "] must have symbol == NOS_NO_INDEX");
          return false;
        }
      } else if (r.symbol >= head.symbol_count) {
        error(path + ": chunk[" + Twine(i) + "] reloc[" + Twine(rIdx) +
              "] symbol index " + Twine(r.symbol) + " out of bounds");
        return false;
      }

      if (r.kind == NOS_RELOC_ABSOLUTE64)
        c.hasBoundFixup = true;
      if (r.kind == NOS_RELOC_THREAD_INDEX_RELATIVE32)
        c.hasThreadIndexReloc = true;
    }

    unitChunks[static_cast<size_t>(c.unit)].push_back(&c);
  }

  // Parse symbols.
  rawSymbols.reserve(static_cast<size_t>(head.symbol_count));
  resolvedSymbols.assign(static_cast<size_t>(head.symbol_count), nullptr);
  for (uint64_t i = 0; i < head.symbol_count; ++i) {
    nos_symbol raw =
        readNosStruct<nos_symbol>(buf + head.symbols + i * head.symbol_bytes);
    if (!checkRange(raw.name, raw.name_bytes, head.strings_bytes)) {
      error(path + ": symbol[" + Twine(i) + "] name out of bounds");
      return false;
    }
    if ((raw.shape & 7) != 0 || (raw.shape_bytes & 7) != 0 ||
        !checkRange(raw.shape, raw.shape_bytes, head.shapes_bytes)) {
      error(path + ": symbol[" + Twine(i) + "] shape out of SHAPES bounds or unaligned");
      return false;
    }
    if (raw.scope != NOS_SCOPE_LOCAL && raw.scope != NOS_SCOPE_IMAGE) {
      error(path + ": symbol[" + Twine(i) + "] has invalid scope " +
            Twine(raw.scope));
      return false;
    }
    const bool isDef = (raw.flags & NOS_SYM_DEFINED) != 0;
    const bool isImp = (raw.flags & NOS_SYM_IMPORT) != 0;
    const bool isExp = (raw.flags & NOS_SYM_EXPORT) != 0;

    if (isDef && isImp) {
      error(path + ": symbol[" + Twine(i) +
            "] cannot have both DEFINED and IMPORT");
      return false;
    }
    if (isDef) {
      if (raw.chunk >= head.chunk_count) {
        error(path + ": symbol[" + Twine(i) + "] chunk index out of bounds");
        return false;
      }
      if (raw.offset > chunks[static_cast<size_t>(raw.chunk)].size) {
        error(path + ": symbol[" + Twine(i) + "] offset out of chunk bounds");
        return false;
      }
    } else if (raw.chunk != NOS_NO_INDEX) {
      error(path + ": undefined symbol[" + Twine(i) +
            "] must have chunk == NOS_NO_INDEX");
      return false;
    }
    if (isImp) {
      if (raw.import_index >= head.import_count) {
        error(path + ": symbol[" + Twine(i) +
              "] import_index out of bounds");
        return false;
      }
      if (raw.scope != NOS_SCOPE_IMAGE) {
        error(path + ": import symbol[" + Twine(i) +
              "] must have NOS_SCOPE_IMAGE");
        return false;
      }
    } else if (raw.import_index != NOS_NO_INDEX) {
      error(path + ": non-import symbol[" + Twine(i) +
            "] must have import_index == NOS_NO_INDEX");
      return false;
    }
    if (isExp && (raw.scope != NOS_SCOPE_IMAGE || !isDef)) {
      error(path + ": export symbol[" + Twine(i) +
            "] must be defined with NOS_SCOPE_IMAGE");
      return false;
    }
    if (raw.scope == NOS_SCOPE_LOCAL && !isDef) {
      error(path + ": local symbol[" + Twine(i) + "] must be defined");
      return false;
    }

    ObjSymbol sym;
    sym.name = strings.slice(static_cast<size_t>(raw.name),
                             static_cast<size_t>(raw.name + raw.name_bytes));
    sym.shape = raw.shape_bytes
                    ? shapes.slice(
                          static_cast<size_t>(raw.shape),
                          static_cast<size_t>(raw.shape + raw.shape_bytes))
                    : StringRef();
    sym.scope = raw.scope;
    sym.flags = raw.flags;
    sym.chunk = raw.chunk;
    sym.offset = raw.offset;
    sym.size = raw.size;
    sym.importIndex = raw.import_index;
    rawSymbols.push_back(sym);
  }

  return true;
}

void LibraryFile::addExport(StringRef name, StringRef shape) {
  auto &shapes = exports[name];
  if (!llvm::is_contained(shapes, shape))
    shapes.push_back(shape);
}

ExportMatch LibraryFile::matchExport(StringRef name, StringRef shape) const {
  auto it = exports.find(name);
  if (it == exports.end() || it->second.empty())
    return ExportMatch::None;
  const auto &shapes = it->second;
  if (shape.empty())
    return shapes.size() == 1 ? ExportMatch::Matched : ExportMatch::Ambiguous;
  for (StringRef s : shapes) {
    if (s == shape)
      return ExportMatch::Matched;
  }
  for (StringRef s : shapes) {
    if (s.empty())
      return ExportMatch::Matched;
  }
  return ExportMatch::ShapeMismatch;
}

bool LibraryFile::parse() {
  const uint8_t *buf = reinterpret_cast<const uint8_t *>(mb.getBufferStart());
  const uint64_t fileSize = static_cast<uint64_t>(mb.getBufferSize());

  if (fileSize < sizeof(nos_image_head)) {
    error(path + ": truncated NOS image header");
    return false;
  }

  nos_image_head head = readNosStruct<nos_image_head>(buf);
  if (head.magic != NOS_MAGIC_U64) {
    error(path + ": invalid NOS magic");
    return false;
  }
  if (head.kind != NOS_KIND_LIBRARY && head.kind != NOS_KIND_KERNEL) {
    error(path + ": input image must be a library (.NLIB) or kernel (.NKRN)");
    return false;
  }
  if (head.machine != NOS_MACHINE_X86_64) {
    error(path + ": unsupported machine " + Twine(head.machine));
    return false;
  }
  if (head.head_bytes < sizeof(nos_image_head) || head.head_bytes > fileSize) {
    error(path + ": invalid image head_bytes");
    return false;
  }
  if (!checkArrayRange(head.tables, head.table_count, head.table_bytes,
                       sizeof(nos_table), fileSize)) {
    error(path + ": tables directory out of bounds");
    return false;
  }

  kind = head.kind;

  bool hasStrings = false;
  nos_table stringsTbl{};
  bool hasShapes = false;
  nos_table shapesTbl{};
  bool hasExports = false;
  nos_table exportsTbl{};
  bool hasForwards = false;
  nos_table forwardsTbl{};

  for (uint64_t i = 0; i < head.table_count; ++i) {
    nos_table tbl =
        readNosStruct<nos_table>(buf + head.tables + i * head.table_bytes);
    if (!checkRange(tbl.offset, tbl.bytes, fileSize)) {
      error(path + ": table[" + Twine(i) + "] out of bounds");
      return false;
    }
    if (!isKnownTableKind(tbl.kind)) {
      if (tbl.flags & NOS_TABLE_REQUIRED) {
        error(path + ": unknown REQUIRED table kind " + Twine(tbl.kind));
        return false;
      }
      continue;
    }
    switch (tbl.kind) {
    case NOS_TABLE_STRINGS:
      hasStrings = true;
      stringsTbl = tbl;
      break;
    case NOS_TABLE_SHAPES:
      hasShapes = true;
      shapesTbl = tbl;
      break;
    case NOS_TABLE_EXPORTS:
      hasExports = true;
      exportsTbl = tbl;
      break;
    case NOS_TABLE_FORWARDS:
      hasForwards = true;
      forwardsTbl = tbl;
      break;
    default:
      break;
    }
  }

  StringRef strings;
  if (hasStrings) {
    strings = StringRef(reinterpret_cast<const char *>(buf + stringsTbl.offset),
                        static_cast<size_t>(stringsTbl.bytes));
  }
  StringRef shapes;
  if (hasShapes) {
    if ((shapesTbl.offset & 7) != 0 || (shapesTbl.bytes & 7) != 0) {
      error(path + ": SHAPES table must be 8-byte aligned");
      return false;
    }
    shapes = StringRef(reinterpret_cast<const char *>(buf + shapesTbl.offset),
                       static_cast<size_t>(shapesTbl.bytes));
  }

  if (head.name_bytes > 0) {
    if (!hasStrings ||
        !checkRange(head.name, head.name_bytes, stringsTbl.bytes)) {
      error(path + ": image name out of STRINGS bounds");
      return false;
    }
    imageName = strings.slice(static_cast<size_t>(head.name),
                              static_cast<size_t>(head.name + head.name_bytes));
  } else {
    error(path + ": library/kernel image has empty name");
    return false;
  }

  if (hasExports && exportsTbl.bytes > 0) {
    if (exportsTbl.entry_bytes < sizeof(nos_export) ||
        exportsTbl.bytes % exportsTbl.entry_bytes != 0) {
      error(path + ": invalid EXPORTS table entry_bytes");
      return false;
    }
    uint64_t count = exportsTbl.bytes / exportsTbl.entry_bytes;
    for (uint64_t i = 0; i < count; ++i) {
      nos_export ex = readNosStruct<nos_export>(
          buf + exportsTbl.offset + i * exportsTbl.entry_bytes);
      if (!hasStrings ||
          !checkRange(ex.name, ex.name_bytes, stringsTbl.bytes)) {
        error(path + ": export[" + Twine(i) + "] name out of STRINGS bounds");
        return false;
      }
      if ((ex.shape & 7) != 0 || (ex.shape_bytes & 7) != 0 ||
          !checkRange(ex.shape, ex.shape_bytes, shapes.size())) {
        error(path + ": export[" + Twine(i) +
              "] shape out of SHAPES bounds or unaligned");
        return false;
      }
      StringRef name = strings.slice(static_cast<size_t>(ex.name),
                                     static_cast<size_t>(ex.name + ex.name_bytes));
      StringRef shape =
          ex.shape_bytes
              ? shapes.slice(static_cast<size_t>(ex.shape),
                             static_cast<size_t>(ex.shape + ex.shape_bytes))
              : StringRef();
      addExport(name, shape);
    }
  }

  if (hasForwards && forwardsTbl.bytes > 0) {
    if (forwardsTbl.entry_bytes < sizeof(nos_forward) ||
        forwardsTbl.bytes % forwardsTbl.entry_bytes != 0) {
      error(path + ": invalid FORWARDS table entry_bytes");
      return false;
    }
    uint64_t count = forwardsTbl.bytes / forwardsTbl.entry_bytes;
    for (uint64_t i = 0; i < count; ++i) {
      nos_forward fw = readNosStruct<nos_forward>(
          buf + forwardsTbl.offset + i * forwardsTbl.entry_bytes);
      if (!hasStrings ||
          !checkRange(fw.name, fw.name_bytes, stringsTbl.bytes)) {
        error(path + ": forward[" + Twine(i) + "] name out of STRINGS bounds");
        return false;
      }
      if ((fw.shape & 7) != 0 || (fw.shape_bytes & 7) != 0 ||
          !checkRange(fw.shape, fw.shape_bytes, shapes.size())) {
        error(path + ": forward[" + Twine(i) +
              "] shape out of SHAPES bounds or unaligned");
        return false;
      }
      StringRef name = strings.slice(static_cast<size_t>(fw.name),
                                     static_cast<size_t>(fw.name + fw.name_bytes));
      StringRef shape =
          fw.shape_bytes
              ? shapes.slice(static_cast<size_t>(fw.shape),
                             static_cast<size_t>(fw.shape + fw.shape_bytes))
              : StringRef();
      addExport(name, shape);
    }
  }

  return true;
}

void addInputFile(StringRef path) {
  ErrorOr<std::unique_ptr<MemoryBuffer>> mbOrErr = MemoryBuffer::getFile(path);
  if (std::error_code ec = mbOrErr.getError()) {
    error("cannot open " + path + ": " + ec.message());
    return;
  }

  std::unique_ptr<MemoryBuffer> &owned =
      *make<std::unique_ptr<MemoryBuffer>>(std::move(*mbOrErr));
  MemoryBufferRef mb = owned->getMemBufferRef();

  if (mb.getBufferSize() < 24) {
    error(path + ": file too small to be a NOS object or image");
    return;
  }

  const uint8_t *buf = reinterpret_cast<const uint8_t *>(mb.getBufferStart());
  uint64_t magic = read64le(buf);
  if (magic != NOS_MAGIC_U64) {
    error(path + ": not a NOS file (invalid magic)");
    return;
  }
  uint64_t kind = read64le(buf + 8);

  if (kind == NOS_KIND_OBJECT) {
    auto *obj = make<ObjectFile>(path, mb);
    if (obj->parse()) {
      obj->fileIndex = static_cast<uint64_t>(ctx.objectFiles.size());
      ctx.objectFiles.push_back(obj);
    }
    return;
  }

  if (kind == NOS_KIND_LIBRARY || kind == NOS_KIND_KERNEL) {
    auto *lib = make<LibraryFile>(path, mb);
    if (lib->parse()) {
      for (const LibraryFile *existing : ctx.libraryFiles) {
        if (existing->imageName == lib->imageName) {
          error("duplicate library '" + lib->imageName + "' (" +
                existing->path + " and " + lib->path + ")");
          return;
        }
      }
      ctx.libraryFiles.push_back(lib);
    }
    return;
  }

  error(path + ": unsupported NOS input file kind " + Twine(kind) +
        " (expected .NOBJ, .NLIB, or .NKRN)");
}

} // namespace lld::nos
