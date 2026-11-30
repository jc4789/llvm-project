//===- Partial.cpp ----------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Partial.h"
#include "Config.h"
#include "InputFiles.h"
#include "Symbols.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/FileOutputBuffer.h"
#include <algorithm>
#include <cstring>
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

bool checkRange(uint64_t offset, uint64_t bytes, uint64_t total) {
  uint64_t end = 0;
  return checkedAdd(offset, bytes, end) && end <= total;
}

struct OutChunkRecord {
  const InputChunk *src = nullptr;
  nos_chunk raw{};
  std::vector<uint8_t> patchedData; // Used when remapping string/shape offsets
  ArrayRef<uint8_t> rawData;        // Used for --attach payloads when src == nullptr
};

} // namespace

void writePartialObject() {
  if (!ctx.libraryFiles.empty()) {
    error("--kind=object only accepts .NOBJ inputs, not libraries");
    return;
  }

  // Union, sort, and deduplicate CPU features.
  std::vector<uint64_t> features;
  for (const ObjectFile *obj : ctx.objectFiles)
    features.insert(features.end(), obj->features.begin(), obj->features.end());
  std::sort(features.begin(), features.end());
  features.erase(std::unique(features.begin(), features.end()), features.end());

  StringPool strPool;
  ShapePool shapePool;
  std::vector<OutChunkRecord> outChunks;
  DenseMap<const InputChunk *, uint64_t> chunkMap;

  // Assign sequential translation unit numbers across all input objects.
  uint64_t totalUnits = 0;
  for (const ObjectFile *obj : ctx.objectFiles) {
    uint64_t unitBase = totalUnits;
    if (!checkedAdd(totalUnits, obj->unitCount, totalUnits)) {
      error("translation unit count overflow in partial link");
      return;
    }

    for (const InputChunk &c : obj->chunks) {
      if (c.discarded)
        continue;
      uint64_t outIdx = static_cast<uint64_t>(outChunks.size());
      chunkMap[&c] = outIdx;

      OutChunkRecord rec;
      rec.src = &c;
      rec.raw.kind = c.kind;
      rec.raw.flags = c.flags;
      rec.raw.unit = unitBase + c.unit;
      rec.raw.align = c.align;
      rec.raw.data_offset = 0;
      rec.raw.bytes = c.size;
      rec.raw.reloc_first = 0;
      rec.raw.reloc_count = 0;
      auto [nameOff, nameBytes] = strPool.add(c.name);
      rec.raw.name = nameOff;
      rec.raw.name_bytes = nameBytes;

      // Remap string/shape-pool references inside DRIVER and FORWARDS chunks.
      if ((c.flags & NOS_CHUNK_DRIVER) != 0 && c.size == sizeof(nos_driver)) {
        nos_driver d = readNosStruct<nos_driver>(c.data.data());
        if (d.name_bytes > 0 &&
            checkRange(d.name, d.name_bytes, obj->strings.size())) {
          StringRef s = obj->strings.slice(
              static_cast<size_t>(d.name),
              static_cast<size_t>(d.name + d.name_bytes));
          auto [off, len] = strPool.add(s);
          d.name = off;
          d.name_bytes = len;
          rec.patchedData.resize(sizeof(nos_driver));
          writeNosStruct(rec.patchedData.data(), d);
        }
      } else if ((c.flags & NOS_CHUNK_FORWARDS) != 0 && c.size > 0 &&
                 c.size % sizeof(nos_forward) == 0) {
        uint64_t count = c.size / sizeof(nos_forward);
        rec.patchedData.resize(static_cast<size_t>(c.size));
        for (uint64_t i = 0; i < count; ++i) {
          nos_forward f = readNosStruct<nos_forward>(
              c.data.data() + i * sizeof(nos_forward));
          if (f.name_bytes > 0 &&
              checkRange(f.name, f.name_bytes, obj->strings.size())) {
            StringRef s = obj->strings.slice(
                static_cast<size_t>(f.name),
                static_cast<size_t>(f.name + f.name_bytes));
            auto [off, len] = strPool.add(s);
            f.name = off;
            f.name_bytes = len;
          }
          if (f.shape_bytes > 0 && (f.shape & 7) == 0 &&
              (f.shape_bytes & 7) == 0 &&
              checkRange(f.shape, f.shape_bytes, obj->shapes.size())) {
            StringRef s = obj->shapes.slice(
                static_cast<size_t>(f.shape),
                static_cast<size_t>(f.shape + f.shape_bytes));
            auto [off, len] = shapePool.add(s);
            f.shape = off;
            f.shape_bytes = len;
          }
          if (f.library_bytes > 0 &&
              checkRange(f.library, f.library_bytes, obj->strings.size())) {
            StringRef s = obj->strings.slice(
                static_cast<size_t>(f.library),
                static_cast<size_t>(f.library + f.library_bytes));
            auto [off, len] = strPool.add(s);
            f.library = off;
            f.library_bytes = len;
          }
          if (f.target_bytes > 0 &&
              checkRange(f.target, f.target_bytes, obj->strings.size())) {
            StringRef s = obj->strings.slice(
                static_cast<size_t>(f.target),
                static_cast<size_t>(f.target + f.target_bytes));
            auto [off, len] = strPool.add(s);
            f.target = off;
            f.target_bytes = len;
          }
          writeNosStruct(rec.patchedData.data() + i * sizeof(nos_forward), f);
        }
      }

      outChunks.push_back(std::move(rec));
    }
  }
  if (totalUnits == 0)
    totalUnits = 1;

  for (const AttachedFile &af : ctx.attachedFiles) {
    OutChunkRecord rec;
    rec.raw.kind = NOS_CHUNK_ATTACHED;
    rec.raw.flags = NOS_CHUNK_KEEP;
    rec.raw.unit = 0;
    rec.raw.align = 8;
    rec.raw.bytes = static_cast<uint64_t>(af.mb.getBufferSize());
    auto [nameOff, nameBytes] = strPool.add(af.name);
    rec.raw.name = nameOff;
    rec.raw.name_bytes = nameBytes;
    rec.rawData = ArrayRef<uint8_t>(
        reinterpret_cast<const uint8_t *>(af.mb.getBufferStart()),
        af.mb.getBufferSize());
    outChunks.push_back(std::move(rec));
  }

  // Build output symbols and deduplicated imports.
  std::vector<nos_symbol> outSymbols;
  std::vector<nos_obj_import> outImports;
  DenseMap<const ObjectFile *, std::vector<uint64_t>> localSymMaps;
  DenseMap<const Symbol *, uint64_t> globalSymMap;

  auto internImport = [&](StringRef lib, uint64_t flags) -> uint64_t {
    auto [libOff, libBytes] = strPool.add(lib);
    for (uint64_t i = 0; i < outImports.size(); ++i) {
      if (outImports[static_cast<size_t>(i)].library == libOff &&
          outImports[static_cast<size_t>(i)].library_bytes == libBytes &&
          outImports[static_cast<size_t>(i)].flags == flags)
        return i;
    }
    nos_obj_import imp{};
    imp.library = libOff;
    imp.library_bytes = libBytes;
    imp.flags = flags;
    uint64_t idx = static_cast<uint64_t>(outImports.size());
    outImports.push_back(imp);
    return idx;
  };

  // Emit LOCAL symbols for non-discarded chunks.
  for (const ObjectFile *obj : ctx.objectFiles) {
    auto &lmap = localSymMaps[obj];
    lmap.assign(obj->rawSymbols.size(), NOS_NO_INDEX);
    for (size_t i = 0; i < obj->rawSymbols.size(); ++i) {
      const ObjSymbol &raw = obj->rawSymbols[i];
      if (raw.scope != NOS_SCOPE_LOCAL)
        continue;
      const InputChunk *c = &obj->chunks[static_cast<size_t>(raw.chunk)];
      auto it = chunkMap.find(c);
      if (it == chunkMap.end())
        continue;

      uint64_t outIdx = static_cast<uint64_t>(outSymbols.size());
      lmap[i] = outIdx;

      nos_symbol sym{};
      auto [nameOff, nameBytes] = strPool.add(raw.name);
      auto [shapeOff, shapeBytes] = shapePool.add(raw.shape);
      sym.name = nameOff;
      sym.name_bytes = nameBytes;
      sym.shape = shapeOff;
      sym.shape_bytes = shapeBytes;
      sym.scope = NOS_SCOPE_LOCAL;
      sym.flags = raw.flags;
      sym.chunk = it->second;
      sym.offset = raw.offset;
      sym.size = raw.size;
      sym.import_index = NOS_NO_INDEX;
      outSymbols.push_back(sym);
    }
  }

  // Emit merged IMAGE symbols.
  for (const Symbol *sym : ctx.symtab->symbols) {
    uint64_t outIdx = static_cast<uint64_t>(outSymbols.size());
    globalSymMap[sym] = outIdx;

    nos_symbol out{};
    auto [nameOff, nameBytes] = strPool.add(sym->name);
    auto [shapeOff, shapeBytes] = shapePool.add(sym->shape);
    out.name = nameOff;
    out.name_bytes = nameBytes;
    out.shape = shapeOff;
    out.shape_bytes = shapeBytes;
    out.scope = NOS_SCOPE_IMAGE;
    out.flags = sym->flags;
    out.size = sym->size;

    if (sym->isDefined()) {
      auto it = chunkMap.find(sym->chunk);
      if (it == chunkMap.end()) {
        error("internal error: defined symbol '" + sym->name +
              "' chunk missing in partial link");
        return;
      }
      out.chunk = it->second;
      out.offset = sym->offset;
      out.import_index = NOS_NO_INDEX;
    } else if (sym->isImported()) {
      out.chunk = NOS_NO_INDEX;
      out.offset = 0;
      out.import_index = internImport(sym->importLib, sym->importFlags);
    } else {
      out.chunk = NOS_NO_INDEX;
      out.offset = 0;
      out.import_index = NOS_NO_INDEX;
    }
    outSymbols.push_back(out);
  }

  // Remap relocations for all kept chunks.
  std::vector<nos_relocation> outRelocs;
  for (OutChunkRecord &rec : outChunks) {
    const InputChunk *c = rec.src;
    if (!c)
      continue;
    const ObjectFile *obj = c->file;
    rec.raw.reloc_first = static_cast<uint64_t>(outRelocs.size());
    rec.raw.reloc_count = static_cast<uint64_t>(c->relocs.size());

    const auto &lmap = localSymMaps[obj];
    for (const nos_relocation &r : c->relocs) {
      nos_relocation nr = r;
      if (r.symbol != NOS_NO_INDEX) {
        const ObjSymbol &raw = obj->rawSymbols[static_cast<size_t>(r.symbol)];
        if (raw.scope == NOS_SCOPE_LOCAL) {
          uint64_t mapped = lmap[static_cast<size_t>(r.symbol)];
          if (mapped == NOS_NO_INDEX) {
            error(obj->path + ": relocation references discarded local symbol");
            return;
          }
          nr.symbol = mapped;
        } else {
          const Symbol *gsym =
              obj->resolvedSymbols[static_cast<size_t>(r.symbol)];
          nr.symbol = globalSymMap[gsym];
        }
      }
      outRelocs.push_back(nr);
    }
  }

  if (errorCount() > 0)
    return;

  // Compute file layout.
  uint64_t cursor = sizeof(nos_object_head);
  uint64_t featuresOff = 0;
  if (!features.empty()) {
    cursor = alignToU64(cursor, 8);
    featuresOff = cursor;
    cursor += static_cast<uint64_t>(features.size()) * sizeof(uint64_t);
  }

  uint64_t stringsOff = 0;
  if (!strPool.empty()) {
    stringsOff = cursor;
    cursor += strPool.size();
  }

  uint64_t shapesOff = 0;
  if (!shapePool.empty()) {
    cursor = alignToU64(cursor, 8);
    shapesOff = cursor;
    cursor += shapePool.size();
  }

  uint64_t chunksOff = 0;
  if (!outChunks.empty()) {
    cursor = alignToU64(cursor, 8);
    chunksOff = cursor;
    cursor += static_cast<uint64_t>(outChunks.size()) * sizeof(nos_chunk);
  }

  uint64_t symbolsOff = 0;
  if (!outSymbols.empty()) {
    cursor = alignToU64(cursor, 8);
    symbolsOff = cursor;
    cursor += static_cast<uint64_t>(outSymbols.size()) * sizeof(nos_symbol);
  }

  uint64_t relocsOff = 0;
  if (!outRelocs.empty()) {
    cursor = alignToU64(cursor, 8);
    relocsOff = cursor;
    cursor += static_cast<uint64_t>(outRelocs.size()) * sizeof(nos_relocation);
  }

  uint64_t importsOff = 0;
  if (!outImports.empty()) {
    cursor = alignToU64(cursor, 8);
    importsOff = cursor;
    cursor += static_cast<uint64_t>(outImports.size()) * sizeof(nos_obj_import);
  }

  for (OutChunkRecord &rec : outChunks) {
    const bool isZero = (rec.raw.kind == NOS_CHUNK_ZERO ||
                         rec.raw.kind == NOS_CHUNK_THREAD_ZERO);
    if (isZero || rec.raw.bytes == 0) {
      rec.raw.data_offset = 0;
      continue;
    }
    uint64_t aligned = 0;
    if (!checkedAlignTo(cursor, rec.raw.align, aligned) ||
        !checkedAdd(aligned, rec.raw.bytes, cursor)) {
      error("output .NOBJ file size overflow");
      return;
    }
    rec.raw.data_offset = aligned;
  }

  const uint64_t totalBytes = cursor;
  Expected<std::unique_ptr<FileOutputBuffer>> bufOrErr =
      FileOutputBuffer::create(ctx.arg.outFile, static_cast<size_t>(totalBytes));
  if (!bufOrErr) {
    error("cannot open output file " + ctx.arg.outFile + ": " +
          llvm::toString(bufOrErr.takeError()));
    return;
  }
  std::unique_ptr<FileOutputBuffer> buffer = std::move(*bufOrErr);
  uint8_t *out = buffer->getBufferStart();
  std::memset(out, 0, static_cast<size_t>(totalBytes));

  nos_object_head head{};
  head.magic = NOS_MAGIC_U64;
  head.kind = NOS_KIND_OBJECT;
  head.machine = NOS_MACHINE_X86_64;
  head.head_bytes = sizeof(nos_object_head);
  head.features = featuresOff;
  head.feature_count = static_cast<uint64_t>(features.size());
  head.unit_count = totalUnits;
  head.strings = stringsOff;
  head.strings_bytes = strPool.size();
  head.shapes = shapesOff;
  head.shapes_bytes = shapePool.size();
  head.chunks = chunksOff;
  head.chunk_count = static_cast<uint64_t>(outChunks.size());
  head.chunk_bytes = sizeof(nos_chunk);
  head.symbols = symbolsOff;
  head.symbol_count = static_cast<uint64_t>(outSymbols.size());
  head.symbol_bytes = sizeof(nos_symbol);
  head.relocations = relocsOff;
  head.relocation_count = static_cast<uint64_t>(outRelocs.size());
  head.relocation_bytes = sizeof(nos_relocation);
  head.imports = importsOff;
  head.import_count = static_cast<uint64_t>(outImports.size());
  head.import_bytes = sizeof(nos_obj_import);
  writeNosStruct(out, head);

  for (size_t i = 0; i < features.size(); ++i)
    write64le(out + featuresOff + i * sizeof(uint64_t), features[i]);

  if (!strPool.empty())
    std::memcpy(out + stringsOff, strPool.bytes().data(),
                static_cast<size_t>(strPool.size()));

  if (!shapePool.empty())
    std::memcpy(out + shapesOff, shapePool.bytes().data(),
                static_cast<size_t>(shapePool.size()));

  for (size_t i = 0; i < outChunks.size(); ++i)
    writeNosStruct(out + chunksOff + i * sizeof(nos_chunk), outChunks[i].raw);

  for (size_t i = 0; i < outSymbols.size(); ++i)
    writeNosStruct(out + symbolsOff + i * sizeof(nos_symbol), outSymbols[i]);

  for (size_t i = 0; i < outRelocs.size(); ++i)
    writeNosStruct(out + relocsOff + i * sizeof(nos_relocation), outRelocs[i]);

  for (size_t i = 0; i < outImports.size(); ++i)
    writeNosStruct(out + importsOff + i * sizeof(nos_obj_import), outImports[i]);

  for (const OutChunkRecord &rec : outChunks) {
    const bool isZero = (rec.raw.kind == NOS_CHUNK_ZERO ||
                         rec.raw.kind == NOS_CHUNK_THREAD_ZERO);
    if (isZero || rec.raw.bytes == 0)
      continue;
    if (!rec.patchedData.empty()) {
      std::memcpy(out + rec.raw.data_offset, rec.patchedData.data(),
                  static_cast<size_t>(rec.raw.bytes));
    } else if (rec.src) {
      std::memcpy(out + rec.raw.data_offset, rec.src->data.data(),
                  static_cast<size_t>(rec.raw.bytes));
    } else {
      std::memcpy(out + rec.raw.data_offset, rec.rawData.data(),
                  static_cast<size_t>(rec.raw.bytes));
    }
  }

  if (Error e = buffer->commit())
    error("failed to write " + ctx.arg.outFile + ": " +
          llvm::toString(std::move(e)));
}

} // namespace lld::nos
