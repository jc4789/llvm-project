//===- Writer.cpp -----------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Writer.h"
#include "Config.h"
#include "InputFiles.h"
#include "Layout.h"
#include "Symbols.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/FileOutputBuffer.h"
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <limits>
#include <vector>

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

template <typename T> void writeNosStruct(uint8_t *p, const T &val) {
  static_assert(sizeof(T) % 8 == 0, "NOS struct must be a multiple of 8 bytes");
  uint64_t words[sizeof(T) / 8];
  std::memcpy(words, &val, sizeof(T));
  for (size_t i = 0; i < sizeof(T) / 8; ++i)
    write64le(p + i * 8, words[i]);
}

bool fitsInt32(int64_t v) {
  return v >= std::numeric_limits<int32_t>::min() &&
         v <= std::numeric_limits<int32_t>::max();
}

uint64_t outputKindToNosKind(OutputKind k) {
  switch (k) {
  case OutputKind::Program:
    return NOS_KIND_PROGRAM;
  case OutputKind::Library:
    return NOS_KIND_LIBRARY;
  case OutputKind::Driver:
    return NOS_KIND_DRIVER;
  case OutputKind::Kernel:
    return NOS_KIND_KERNEL;
  default:
    return NOS_KIND_PROGRAM;
  }
}

struct ResolvedTarget {
  bool isImported = false;
  bool isValid = false;
  const InputChunk *chunk = nullptr;
  uint64_t offsetInChunk = 0;
  const Symbol *globalSym = nullptr;
  StringRef name;
};

ResolvedTarget resolveRelocTarget(const ObjectFile *obj, uint64_t symIdx) {
  ResolvedTarget res;
  if (symIdx == NOS_NO_INDEX)
    return res;
  const ObjSymbol &raw = obj->rawSymbols[static_cast<size_t>(symIdx)];
  res.name = raw.name;
  if (raw.scope == NOS_SCOPE_LOCAL) {
    if ((raw.flags & NOS_SYM_DEFINED) == 0)
      return res;
    res.isValid = true;
    res.chunk = &obj->chunks[static_cast<size_t>(raw.chunk)];
    res.offsetInChunk = raw.offset;
    return res;
  }

  const Symbol *sym = obj->resolvedSymbols[static_cast<size_t>(symIdx)];
  res.globalSym = sym;
  if (!sym)
    return res;
  if (sym->isImported()) {
    res.isValid = true;
    res.isImported = true;
    return res;
  }
  if (sym->isDefined() && sym->chunk) {
    res.isValid = true;
    res.chunk = sym->chunk;
    res.offsetInChunk = sym->offset;
    return res;
  }
  return res;
}

uint64_t resolveHeaderSymbolOffset(StringRef name) {
  if (name.empty())
    return 0;
  bool ambiguous = false;
  const Symbol *sym = ctx.symtab->findUniqueDefined(name, ambiguous);
  if (ambiguous || !sym || !sym->isDefined() || !sym->chunk)
    return 0;
  return sym->chunk->outputOffset + sym->offset;
}

enum class ChunkFixupMode : uint8_t {
  None,
  Bound,
  DataBound,
};

} // namespace

void writeNosImage() {
  ImageLayout layout;
  if (!computeImageLayout(layout) || errorCount() > 0)
    return;

  unsigned bufFlags = 0;
  if (ctx.arg.kind == OutputKind::Program)
    bufFlags = FileOutputBuffer::F_executable;

  Expected<std::unique_ptr<FileOutputBuffer>> bufOrErr =
      FileOutputBuffer::create(ctx.arg.outFile,
                               static_cast<size_t>(layout.fileBytes), bufFlags);
  if (!bufOrErr) {
    error("cannot open output file " + ctx.arg.outFile + ": " +
          llvm::toString(bufOrErr.takeError()));
    return;
  }
  std::unique_ptr<FileOutputBuffer> buffer = std::move(*bufOrErr);
  uint8_t *out = buffer->getBufferStart();
  std::memset(out, 0, static_cast<size_t>(layout.fileBytes));

  // 1. Write nos_image_head (136 bytes) at offset 0.
  nos_image_head head{};
  head.magic = NOS_MAGIC_U64;
  head.kind = outputKindToNosKind(ctx.arg.kind);
  head.machine = NOS_MACHINE_X86_64;
  head.head_bytes = sizeof(nos_image_head);
  head.features = layout.featuresOffset;
  head.feature_count = static_cast<uint64_t>(layout.features.size());
  head.image_bytes = layout.imageBytes;
  head.page_bytes = NOS_PAGE_BYTES;
  head.entry = resolveHeaderSymbolOffset(ctx.arg.entrySym);
  head.name = layout.imageNameOff;
  head.name_bytes = layout.imageNameBytes;
  head.regions = layout.regionsOffset;
  head.region_count = static_cast<uint64_t>(layout.regions.size());
  head.region_bytes = sizeof(nos_region);
  head.tables = layout.tablesOffset;
  head.table_count = static_cast<uint64_t>(layout.tables.size());
  head.table_bytes = sizeof(nos_table);
  writeNosStruct(out, head);

  // 2. Write features[], regions[], tables[].
  for (size_t i = 0; i < layout.features.size(); ++i)
    write64le(out + layout.featuresOffset + i * sizeof(uint64_t),
              layout.features[i]);

  for (size_t i = 0; i < layout.regions.size(); ++i)
    writeNosStruct(out + layout.regionsOffset + i * sizeof(nos_region),
                   layout.regions[i]);

  for (size_t i = 0; i < layout.tables.size(); ++i)
    writeNosStruct(out + layout.tablesOffset + i * sizeof(nos_table),
                   layout.tables[i]);

  // 3. Write NOS_TABLE_STRINGS and NOS_TABLE_SHAPES.
  if (!layout.strings.empty()) {
    std::memcpy(out + layout.stringsTableOffset, layout.strings.bytes().data(),
                static_cast<size_t>(layout.strings.size()));
  }
  if (!layout.shapes.empty()) {
    std::memcpy(out + layout.shapesTableOffset, layout.shapes.bytes().data(),
                static_cast<size_t>(layout.shapes.size()));
  }

  // 4. Copy raw bytes of live CODE, CONSTANT, BOUND, DATA, DATA_BOUND, and
  //    TLS template chunks.
  auto copyChunkList = [&](const std::vector<InputChunk *> &chunks) {
    for (const InputChunk *c : chunks) {
      if (c->size > 0)
        std::memcpy(out + c->outputOffset, c->data.data(),
                    static_cast<size_t>(c->size));
    }
  };
  copyChunkList(layout.codeChunks);
  copyChunkList(layout.constantChunks);
  copyChunkList(layout.boundChunks);
  copyChunkList(layout.dataChunks);
  copyChunkList(layout.dataBoundChunks);

  if (layout.hasTls && layout.tlsFileBytes > 0) {
    for (const InputChunk *c : layout.tlsDataChunks) {
      if (c->size > 0) {
        std::memcpy(out + layout.tlsTemplateOffset + c->regionRelOffset,
                    c->data.data(), static_cast<size_t>(c->size));
      }
    }
  }

  // 5. Emit synthesized 6-byte `jmp qword ptr [rip + disp32]` stubs in CODE.
  for (const Symbol *sym : layout.jmpStubSymbols) {
    const uint64_t stubOff = sym->jmpStubOffset;
    const uint64_t slotOff = sym->importSlotOffset;
    const int64_t disp =
        static_cast<int64_t>(slotOff) - static_cast<int64_t>(stubOff + 6);
    if (!fitsInt32(disp)) {
      error("import stub displacement overflow for symbol '" + sym->name + "'");
      return;
    }
    out[stubOff + 0] = 0xFF;
    out[stubOff + 1] = 0x25;
    write32le(out + stubOff + 2, static_cast<uint32_t>(static_cast<int32_t>(disp)));
  }

  // 6. Prepare ADDRESS_MAP bitmaps and ADDRESS_LIST vector.
  const uint64_t boundWords = alignToU64(layout.boundContentBytes, 8) / 8;
  const uint64_t dataBoundWords = alignToU64(layout.dataBoundContentBytes, 8) / 8;
  std::vector<uint8_t> boundBitmap(
      layout.boundAlignedFixupCount > 0
          ? static_cast<size_t>((boundWords + 7) / 8)
          : 0,
      0);
  std::vector<uint8_t> dataBoundBitmap(
      layout.dataBoundAlignedFixupCount > 0
          ? static_cast<size_t>((dataBoundWords + 7) / 8)
          : 0,
      0);
  std::vector<uint64_t> unalignedAddrs;
  unalignedAddrs.reserve(static_cast<size_t>(layout.unalignedFixupCount));

  auto recordBaseFixup = [&](uint64_t siteOff, ChunkFixupMode mode) {
    if (siteOff % 8 != 0) {
      unalignedAddrs.push_back(siteOff);
      return;
    }
    if (mode == ChunkFixupMode::Bound) {
      uint64_t wordIdx = (siteOff - layout.boundOffset) / 8;
      boundBitmap[static_cast<size_t>(wordIdx >> 3)] |=
          static_cast<uint8_t>(1u << (wordIdx & 7));
    } else if (mode == ChunkFixupMode::DataBound) {
      uint64_t wordIdx = (siteOff - layout.dataBoundOffset) / 8;
      dataBoundBitmap[static_cast<size_t>(wordIdx >> 3)] |=
          static_cast<uint8_t>(1u << (wordIdx & 7));
    }
  };

  // 7. Apply all 9 NOS_RELOC_* kinds across all live code/data/TLS chunks.
  auto applyChunkRelocs = [&](const InputChunk *c, uint64_t chunkImageOff,
                              ChunkFixupMode fixupMode) {
    const ObjectFile *obj = c->file;
    for (const nos_relocation &r : c->relocs) {
      const uint64_t siteOff = chunkImageOff + r.offset;
      const int64_t addend = static_cast<int64_t>(r.addend);
      uint8_t *loc = out + siteOff;

      switch (r.kind) {
      case NOS_RELOC_ABSOLUTE64: {
        if (fixupMode == ChunkFixupMode::None) {
          error(obj->path + ": ABSOLUTE64 relocation in non-bound chunk");
          continue;
        }
        ResolvedTarget t = resolveRelocTarget(obj, r.symbol);
        if (!t.isValid) {
          error(obj->path + ": unresolved ABSOLUTE64 target '" + t.name + "'");
          continue;
        }
        if (t.isImported) {
          // Word is filled by kernel via NOS_TABLE_IMPORTS; leave 0 in file.
          write64le(loc, 0);
        } else {
          if (t.chunk->kind == NOS_CHUNK_THREAD_DATA ||
              t.chunk->kind == NOS_CHUNK_THREAD_ZERO) {
            error(obj->path + ": ABSOLUTE64 cannot target thread-local symbol '" +
                  t.name + "'");
            continue;
          }
          uint64_t targetOff = t.chunk->outputOffset + t.offsetInChunk;
          uint64_t val = static_cast<uint64_t>(static_cast<int64_t>(targetOff) +
                                               addend);
          write64le(loc, val);
          recordBaseFixup(siteOff, fixupMode);
        }
        break;
      }

      case NOS_RELOC_RELATIVE32: {
        ResolvedTarget t = resolveRelocTarget(obj, r.symbol);
        if (!t.isValid) {
          error(obj->path + ": unresolved RELATIVE32 target '" + t.name + "'");
          continue;
        }
        uint64_t targetOff = 0;
        if (t.isImported) {
          if (!t.globalSym || t.globalSym->jmpStubOffset == NOS_NO_INDEX) {
            error(obj->path + ": RELATIVE32 targets imported symbol '" +
                  t.name + "' without jmp stub");
            continue;
          }
          targetOff = t.globalSym->jmpStubOffset;
        } else {
          if (t.chunk->kind == NOS_CHUNK_THREAD_DATA ||
              t.chunk->kind == NOS_CHUNK_THREAD_ZERO) {
            error(obj->path + ": RELATIVE32 cannot target thread-local symbol '" +
                  t.name + "'");
            continue;
          }
          targetOff = t.chunk->outputOffset + t.offsetInChunk;
        }
        int64_t val = static_cast<int64_t>(targetOff) + addend -
                      static_cast<int64_t>(siteOff + 4);
        if (!fitsInt32(val)) {
          error(obj->path + ": RELATIVE32 relocation overflow for '" + t.name +
                "'");
          continue;
        }
        write32le(loc, static_cast<uint32_t>(static_cast<int32_t>(val)));
        break;
      }

      case NOS_RELOC_RELATIVE64: {
        ResolvedTarget t = resolveRelocTarget(obj, r.symbol);
        if (!t.isValid) {
          error(obj->path + ": unresolved RELATIVE64 target '" + t.name + "'");
          continue;
        }
        uint64_t targetOff = 0;
        if (t.isImported) {
          if (!t.globalSym || t.globalSym->jmpStubOffset == NOS_NO_INDEX) {
            error(obj->path + ": RELATIVE64 targets imported symbol '" +
                  t.name + "' without jmp stub");
            continue;
          }
          targetOff = t.globalSym->jmpStubOffset;
        } else {
          if (t.chunk->kind == NOS_CHUNK_THREAD_DATA ||
              t.chunk->kind == NOS_CHUNK_THREAD_ZERO) {
            error(obj->path + ": RELATIVE64 cannot target thread-local symbol '" +
                  t.name + "'");
            continue;
          }
          targetOff = t.chunk->outputOffset + t.offsetInChunk;
        }
        int64_t val = static_cast<int64_t>(targetOff) + addend -
                      static_cast<int64_t>(siteOff);
        write64le(loc, static_cast<uint64_t>(val));
        break;
      }

      case NOS_RELOC_IMAGE64: {
        ResolvedTarget t = resolveRelocTarget(obj, r.symbol);
        if (!t.isValid) {
          error(obj->path + ": unresolved IMAGE64 target '" + t.name + "'");
          continue;
        }
        uint64_t targetOff = 0;
        if (t.isImported) {
          if (!t.globalSym || t.globalSym->jmpStubOffset == NOS_NO_INDEX) {
            error(obj->path + ": IMAGE64 targets imported symbol '" + t.name +
                  "' without jmp stub");
            continue;
          }
          targetOff = t.globalSym->jmpStubOffset;
        } else {
          if (t.chunk->kind == NOS_CHUNK_THREAD_DATA ||
              t.chunk->kind == NOS_CHUNK_THREAD_ZERO) {
            error(obj->path + ": IMAGE64 cannot target thread-local symbol '" +
                  t.name + "'");
            continue;
          }
          targetOff = t.chunk->outputOffset + t.offsetInChunk;
        }
        uint64_t val = static_cast<uint64_t>(static_cast<int64_t>(targetOff) +
                                             addend);
        write64le(loc, val);
        break;
      }

      case NOS_RELOC_THREAD32:
      case NOS_RELOC_THREAD64:
      case NOS_RELOC_THREAD_DIRECT32: {
        if (ctx.arg.kind == OutputKind::Kernel ||
            ctx.arg.kind == OutputKind::Driver) {
          error(obj->path +
                ": TLS relocation is not permitted in --kind=kernel or --kind=driver");
          continue;
        }
        if (r.kind == NOS_RELOC_THREAD_DIRECT32 &&
            ctx.arg.kind != OutputKind::Program) {
          error(obj->path +
                ": NOS_RELOC_THREAD_DIRECT32 is only permitted in --kind=program");
          continue;
        }
        ResolvedTarget t = resolveRelocTarget(obj, r.symbol);
        if (!t.isValid || t.isImported || !t.chunk ||
            (t.chunk->kind != NOS_CHUNK_THREAD_DATA &&
             t.chunk->kind != NOS_CHUNK_THREAD_ZERO)) {
          error(obj->path + ": THREAD relocation target '" + t.name +
                "' must be a defined thread-local symbol in this image");
          continue;
        }
        // Nocturne TLS offsets are always positive [0..T) from the start of the
        // image's TLS block (both FSBASE direct and GSBASE indexed; docs/nos.md §3.6).
        const uint64_t blockOff = t.chunk->outputOffset + t.offsetInChunk;
        const int64_t val = static_cast<int64_t>(blockOff) + addend;
        if (r.kind == NOS_RELOC_THREAD32 ||
            r.kind == NOS_RELOC_THREAD_DIRECT32) {
          if (!fitsInt32(val)) {
            error(obj->path + ": 32-bit THREAD relocation overflow for '" +
                  t.name + "'");
            continue;
          }
          write32le(loc, static_cast<uint32_t>(static_cast<int32_t>(val)));
        } else {
          write64le(loc, static_cast<uint64_t>(val));
        }
        break;
      }

      case NOS_RELOC_IMPORT_RELATIVE32: {
        ResolvedTarget t = resolveRelocTarget(obj, r.symbol);
        if (!t.isValid || !t.isImported || !t.globalSym ||
            t.globalSym->importSlotOffset == NOS_NO_INDEX) {
          error(obj->path + ": IMPORT_RELATIVE32 target '" + t.name +
                "' is not an imported symbol with a BOUND slot");
          continue;
        }
        int64_t val = static_cast<int64_t>(t.globalSym->importSlotOffset) +
                      addend - static_cast<int64_t>(siteOff + 4);
        if (!fitsInt32(val)) {
          error(obj->path + ": IMPORT_RELATIVE32 relocation overflow for '" +
                t.name + "'");
          continue;
        }
        write32le(loc, static_cast<uint32_t>(static_cast<int32_t>(val)));
        break;
      }

      case NOS_RELOC_THREAD_INDEX_RELATIVE32: {
        if (ctx.arg.kind == OutputKind::Kernel ||
            ctx.arg.kind == OutputKind::Driver) {
          error(obj->path +
                ": THREAD_INDEX_RELATIVE32 is not permitted in --kind=kernel or --kind=driver");
          continue;
        }
        if (layout.threadIndexOffset == NOS_NO_INDEX) {
          error(obj->path +
                ": THREAD_INDEX_RELATIVE32 used without allocated thread_index");
          continue;
        }
        int64_t val = static_cast<int64_t>(layout.threadIndexOffset) + addend -
                      static_cast<int64_t>(siteOff + 4);
        if (!fitsInt32(val)) {
          error(obj->path + ": THREAD_INDEX_RELATIVE32 relocation overflow");
          continue;
        }
        write32le(loc, static_cast<uint32_t>(static_cast<int32_t>(val)));
        break;
      }

      default:
        error(obj->path + ": unsupported relocation kind " + Twine(r.kind));
        break;
      }
    }
  };

  for (const InputChunk *c : layout.codeChunks)
    applyChunkRelocs(c, c->outputOffset, ChunkFixupMode::None);
  for (const InputChunk *c : layout.constantChunks)
    applyChunkRelocs(c, c->outputOffset, ChunkFixupMode::None);
  for (const InputChunk *c : layout.boundChunks)
    applyChunkRelocs(c, c->outputOffset, ChunkFixupMode::Bound);
  for (const InputChunk *c : layout.dataChunks)
    applyChunkRelocs(c, c->outputOffset, ChunkFixupMode::None);
  for (const InputChunk *c : layout.dataBoundChunks)
    applyChunkRelocs(c, c->outputOffset, ChunkFixupMode::DataBound);
  if (layout.hasTls && layout.tlsFileBytes > 0) {
    ChunkFixupMode tlsMode =
        layout.tlsTemplateInBound ? ChunkFixupMode::Bound : ChunkFixupMode::None;
    for (const InputChunk *c : layout.tlsDataChunks)
      applyChunkRelocs(c, layout.tlsTemplateOffset + c->regionRelOffset,
                       tlsMode);
  }

  // 8. Write NOS_TABLE_ADDRESS_MAP.
  if (layout.addressMapBytes > 0) {
    uint8_t *tbl = out + layout.addressMapOffset;
    uint64_t entryCount =
        (layout.boundAlignedFixupCount > 0 ? 1 : 0) +
        (layout.dataBoundAlignedFixupCount > 0 ? 1 : 0);
    write64le(tbl, entryCount);

    uint64_t descOff = sizeof(uint64_t);
    uint64_t bitsOff =
        sizeof(uint64_t) + entryCount * sizeof(nos_address_map);

    if (layout.boundAlignedFixupCount > 0) {
      bitsOff = alignToU64(bitsOff, 8);
      nos_address_map desc{};
      desc.region_offset = layout.boundOffset;
      desc.word_count = boundWords;
      desc.bits_offset = bitsOff;
      desc.bits_bytes = static_cast<uint64_t>(boundBitmap.size());
      writeNosStruct(tbl + descOff, desc);
      descOff += sizeof(nos_address_map);
      if (!boundBitmap.empty())
        std::memcpy(tbl + bitsOff, boundBitmap.data(), boundBitmap.size());
      bitsOff += static_cast<uint64_t>(boundBitmap.size());
    }
    if (layout.dataBoundAlignedFixupCount > 0) {
      bitsOff = alignToU64(bitsOff, 8);
      nos_address_map desc{};
      desc.region_offset = layout.dataBoundOffset;
      desc.word_count = dataBoundWords;
      desc.bits_offset = bitsOff;
      desc.bits_bytes = static_cast<uint64_t>(dataBoundBitmap.size());
      writeNosStruct(tbl + descOff, desc);
      descOff += sizeof(nos_address_map);
      if (!dataBoundBitmap.empty())
        std::memcpy(tbl + bitsOff, dataBoundBitmap.data(),
                    dataBoundBitmap.size());
    }
  }

  // 9. Write NOS_TABLE_ADDRESS_LIST.
  if (layout.addressListBytes > 0) {
    std::sort(unalignedAddrs.begin(), unalignedAddrs.end());
    for (size_t i = 0; i < unalignedAddrs.size(); ++i)
      write64le(out + layout.addressListOffset + i * sizeof(uint64_t),
                unalignedAddrs[i]);
  }

  // 10. Write NOS_TABLE_LIBRARIES and NOS_TABLE_IMPORTS.
  for (size_t i = 0; i < layout.libraries.size(); ++i) {
    writeNosStruct(out + layout.librariesTableOffset + i * sizeof(nos_library),
                   layout.libraries[i]);
  }
  for (size_t i = 0; i < layout.imports.size(); ++i) {
    const ImportEntry &ie = layout.imports[i];
    nos_import imp{};
    imp.name = ie.nameOff;
    imp.name_bytes = ie.nameBytes;
    imp.shape = ie.shapeOff;
    imp.shape_bytes = ie.shapeBytes;
    imp.target_offset = ie.targetOffset;
    imp.addend = ie.addend;
    imp.flags = ie.flags;
    writeNosStruct(out + layout.importsTableOffset + i * sizeof(nos_import),
                   imp);
  }

  // 11. Write NOS_TABLE_EXPORTS ((name, shape) byte-sorted) and
  //     NOS_TABLE_EXPORT_INDEX ((name_hash, shape_hash, export_index) sorted).
  if (!layout.exports.empty()) {
    std::vector<nos_export_index> exportIndex;
    exportIndex.reserve(layout.exports.size());
    for (size_t i = 0; i < layout.exports.size(); ++i) {
      const ExportEntry &ex = layout.exports[i];
      nos_export raw{};
      raw.name = ex.nameOff;
      raw.name_bytes = ex.nameBytes;
      raw.shape = ex.shapeOff;
      raw.shape_bytes = ex.shapeBytes;
      raw.offset = ex.sym->chunk->outputOffset + ex.sym->offset;
      writeNosStruct(out + layout.exportsTableOffset + i * sizeof(nos_export),
                     raw);

      nos_export_index idx{};
      idx.name_hash =
          nos_hash_name(ex.name.data(), static_cast<uint64_t>(ex.name.size()));
      idx.shape_hash = ex.shape.empty()
                           ? 0
                           : nos_hash_bytes(
                                 ex.shape.data(),
                                 static_cast<uint64_t>(ex.shape.size()));
      idx.export_index = static_cast<uint64_t>(i);
      exportIndex.push_back(idx);
    }

    std::sort(exportIndex.begin(), exportIndex.end(),
              [](const nos_export_index &a, const nos_export_index &b) {
                if (a.name_hash != b.name_hash)
                  return a.name_hash < b.name_hash;
                if (a.shape_hash != b.shape_hash)
                  return a.shape_hash < b.shape_hash;
                return a.export_index < b.export_index;
              });
    for (size_t i = 0; i < exportIndex.size(); ++i) {
      writeNosStruct(out + layout.exportIndexTableOffset +
                         i * sizeof(nos_export_index),
                     exportIndex[i]);
    }
  }

  // 12. Write NOS_TABLE_FORWARDS.
  for (size_t i = 0; i < layout.forwards.size(); ++i) {
    const ForwardEntry &fw = layout.forwards[i];
    nos_forward raw{};
    raw.name = fw.nameOff;
    raw.name_bytes = fw.nameBytes;
    raw.shape = fw.shapeOff;
    raw.shape_bytes = fw.shapeBytes;
    raw.library = fw.libOff;
    raw.library_bytes = fw.libBytes;
    raw.target = fw.targetOff;
    raw.target_bytes = fw.targetBytes;
    writeNosStruct(out + layout.forwardsTableOffset + i * sizeof(nos_forward),
                   raw);
  }

  // 13. Write NOS_TABLE_THREAD.
  if (layout.hasTls) {
    nos_thread th{};
    th.template_offset = layout.tlsFileBytes > 0 ? layout.tlsTemplateOffset : 0;
    th.file_bytes = layout.tlsFileBytes;
    th.total_bytes = layout.tlsTotalBytes;
    th.align = layout.tlsAlign;
    th.index_offset = layout.threadIndexOffset;
    writeNosStruct(out + layout.threadTableOffset, th);
  }

  // 14. Write NOS_TABLE_CONSTRUCTORS (image-relative function offsets).
  if (layout.ctorCount > 0) {
    uint64_t outIdx = 0;
    for (const InputChunk *c : layout.ctorChunks) {
      const ObjectFile *obj = c->file;
      uint64_t entries = c->size / sizeof(uint64_t);
      for (uint64_t i = 0; i < entries; ++i) {
        const uint64_t entryOff = i * sizeof(uint64_t);
        uint64_t fnOff = read64le(c->data.data() + entryOff);
        for (const nos_relocation &r : c->relocs) {
          if (r.offset != entryOff)
            continue;
          if (r.kind != NOS_RELOC_IMAGE64 && r.kind != NOS_RELOC_ABSOLUTE64) {
            error(obj->path +
                  ": CONSTRUCTORS relocation must be IMAGE64 or ABSOLUTE64");
            continue;
          }
          ResolvedTarget t = resolveRelocTarget(obj, r.symbol);
          if (!t.isValid) {
            error(obj->path + ": unresolved constructor symbol '" + t.name +
                  "'");
            continue;
          }
          uint64_t baseOff = 0;
          if (t.isImported) {
            if (!t.globalSym || t.globalSym->jmpStubOffset == NOS_NO_INDEX) {
              error(obj->path + ": constructor targets imported symbol '" +
                    t.name + "' without jmp stub");
              continue;
            }
            baseOff = t.globalSym->jmpStubOffset;
          } else {
            baseOff = t.chunk->outputOffset + t.offsetInChunk;
          }
          fnOff = static_cast<uint64_t>(static_cast<int64_t>(baseOff) +
                                        static_cast<int64_t>(r.addend));
        }
        write64le(out + layout.constructorsTableOffset +
                      outIdx * sizeof(uint64_t),
                  fnOff);
        outIdx++;
      }
    }
  }

  // 15. Write NOS_TABLE_UNWIND (32-byte records sorted by ascending start)
  //     and NOS_TABLE_UNWIND_DESCS (deduplicated 56-byte frame descriptors).
  if (!layout.unwindDescs.empty()) {
    for (size_t i = 0; i < layout.unwindDescs.size(); ++i) {
      writeNosStruct(out + layout.unwindDescsTableOffset +
                         i * sizeof(nos_unwind_frame),
                     layout.unwindDescs[i]);
    }
  }
  if (layout.unwindCount > 0) {
    std::vector<nos_unwind> records;
    records.reserve(static_cast<size_t>(layout.unwindCount));

    for (const LiveUnwindRecord &entry : layout.liveUnwindRecords) {
      const InputChunk *c = entry.chunk;
      const ObjectFile *obj = c->file;
      const uint64_t recOff = entry.recIdx * sizeof(nos_obj_unwind);
      nos_obj_unwind raw =
          readNosStruct<nos_obj_unwind>(c->data.data() + recOff);

      for (const nos_relocation &r : c->relocs) {
        if (r.offset < recOff || r.offset >= recOff + sizeof(nos_obj_unwind))
          continue;
        const uint64_t fieldOff = r.offset - recOff;
        if (r.kind != NOS_RELOC_IMAGE64 && r.kind != NOS_RELOC_ABSOLUTE64) {
          error(obj->path +
                ": UNWIND relocation must be IMAGE64 or ABSOLUTE64");
          continue;
        }
        ResolvedTarget t = resolveRelocTarget(obj, r.symbol);
        if (!t.isValid || t.isImported || !t.chunk) {
          error(obj->path + ": invalid UNWIND relocation target '" + t.name +
                "'");
          continue;
        }
        uint64_t targetOff = static_cast<uint64_t>(
            static_cast<int64_t>(t.chunk->outputOffset + t.offsetInChunk) +
            static_cast<int64_t>(r.addend));
        if (fieldOff == offsetof(nos_obj_unwind, start)) {
          raw.start = targetOff;
        } else if (fieldOff == offsetof(nos_obj_unwind, scope)) {
          raw.scope = targetOff;
        } else {
          error(obj->path + ": unexpected UNWIND relocation at field offset " +
                Twine(fieldOff));
        }
      }

      nos_unwind outRec{};
      outRec.start = raw.start;
      outRec.length = raw.length;
      outRec.frame_desc = entry.frameDescIdx;
      outRec.scope = raw.scope;
      records.push_back(outRec);
    }

    std::sort(records.begin(), records.end(),
              [](const nos_unwind &a, const nos_unwind &b) {
                if (a.start != b.start)
                  return a.start < b.start;
                return a.length < b.length;
              });

    for (size_t i = 0; i < records.size(); ++i) {
      writeNosStruct(out + layout.unwindTableOffset + i * sizeof(nos_unwind),
                     records[i]);
    }
  }

  // 16. Write REQUIRED DRIVER / DRIVER_RULES / KERNEL tables.
  if (layout.hasDriver)
    writeNosStruct(out + layout.driverTableOffset, layout.driverEntry);

  if (!layout.driverRulesBytes.empty()) {
    std::memcpy(out + layout.driverRulesTableOffset,
                layout.driverRulesBytes.data(), layout.driverRulesBytes.size());
  }

  if (!layout.kernelBytes.empty()) {
    std::memcpy(out + layout.kernelTableOffset, layout.kernelBytes.data(),
                layout.kernelBytes.size());
  }

  // 17. Write UNMAPPED ATTACHED table and payloads after imageBytes.
  for (size_t i = 0; i < layout.attached.size(); ++i) {
    const AttachedEntry &ae = layout.attached[i];
    nos_attached raw{};
    raw.name = ae.nameOff;
    raw.name_bytes = ae.nameBytes;
    raw.offset = ae.fileOffset;
    raw.bytes = static_cast<uint64_t>(ae.data.size());
    writeNosStruct(out + layout.attachedTableOffset + i * sizeof(nos_attached),
                   raw);
    if (!ae.data.empty()) {
      std::memcpy(out + ae.fileOffset, ae.data.data(), ae.data.size());
    }
  }

  if (errorCount() > 0)
    return;

  if (Error e = buffer->commit())
    error("failed to write " + ctx.arg.outFile + ": " +
          llvm::toString(std::move(e)));
}

} // namespace lld::nos
