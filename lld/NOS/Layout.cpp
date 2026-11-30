//===- Layout.cpp -----------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Layout.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/Support/Endian.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <map>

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

bool isRelocTargetImported(const InputChunk *c, const nos_relocation &r,
                           Symbol *&outSym) {
  outSym = nullptr;
  if (r.symbol == NOS_NO_INDEX)
    return false;
  const ObjectFile *obj = c->file;
  const ObjSymbol &raw = obj->rawSymbols[static_cast<size_t>(r.symbol)];
  if (raw.scope == NOS_SCOPE_LOCAL)
    return false;
  Symbol *sym = obj->resolvedSymbols[static_cast<size_t>(r.symbol)];
  if (sym && sym->isImported()) {
    outSym = sym;
    return true;
  }
  return false;
}

} // namespace

bool isUnwindRecordLive(const InputChunk *c, uint64_t recIdx) {
  const uint64_t recOff = recIdx * sizeof(nos_obj_unwind);
  const ObjectFile *obj = c->file;
  for (const nos_relocation &r : c->relocs) {
    if (r.offset != recOff)
      continue;
    if (r.symbol == NOS_NO_INDEX)
      return true;
    const ObjSymbol &raw = obj->rawSymbols[static_cast<size_t>(r.symbol)];
    if (raw.scope == NOS_SCOPE_LOCAL) {
      if ((raw.flags & NOS_SYM_DEFINED) == 0)
        return false;
      const InputChunk &target = obj->chunks[static_cast<size_t>(raw.chunk)];
      return target.live && !target.discarded;
    }
    if ((raw.flags & NOS_SYM_DEFINED) != 0) {
      const InputChunk &orig = obj->chunks[static_cast<size_t>(raw.chunk)];
      if (orig.discarded)
        return false;
    }
    Symbol *sym = obj->resolvedSymbols[static_cast<size_t>(r.symbol)];
    return sym && sym->isDefined() && sym->chunk && sym->chunk->live &&
           !sym->chunk->discarded;
  }
  return true;
}

bool computeImageLayout(ImageLayout &layout) {
  // 1. Collect CPU features from all input objects (sorted, unique).
  for (const ObjectFile *obj : ctx.objectFiles) {
    layout.features.insert(layout.features.end(), obj->features.begin(),
                           obj->features.end());
  }
  std::sort(layout.features.begin(), layout.features.end());
  layout.features.erase(
      std::unique(layout.features.begin(), layout.features.end()),
      layout.features.end());

  // 2. Intern image name.
  auto [imgNameOff, imgNameBytes] = layout.strings.add(ctx.arg.imageName);
  layout.imageNameOff = imgNameOff;
  layout.imageNameBytes = imgNameBytes;

  // 3. Classify all live chunks into regions and metadata tables.
  bool anyThreadIndexReloc = false;
  for (ObjectFile *obj : ctx.objectFiles) {
    for (InputChunk &c : obj->chunks) {
      if (!c.live || c.discarded)
        continue;

      if (c.hasThreadIndexReloc)
        anyThreadIndexReloc = true;

      if ((c.flags & NOS_CHUNK_DRIVER) != 0) {
        layout.driverChunks.push_back(&c);
        continue;
      }
      if ((c.flags & NOS_CHUNK_DRIVER_RULES) != 0) {
        layout.driverRulesChunks.push_back(&c);
        continue;
      }
      if ((c.flags & NOS_CHUNK_KERNEL) != 0) {
        layout.kernelChunks.push_back(&c);
        continue;
      }
      if ((c.flags & NOS_CHUNK_FORWARDS) != 0) {
        layout.forwardsChunks.push_back(&c);
        continue;
      }

      switch (c.kind) {
      case NOS_CHUNK_CODE:
        if (c.hasBoundFixup) {
          error(obj->path + ": CODE chunk[" + Twine(c.index) +
                "] cannot contain ABSOLUTE64 relocation");
          return false;
        }
        layout.codeChunks.push_back(&c);
        break;
      case NOS_CHUNK_CONSTANT:
        if (c.hasBoundFixup)
          layout.boundChunks.push_back(&c);
        else
          layout.constantChunks.push_back(&c);
        break;
      case NOS_CHUNK_DATA:
        if (c.hasBoundFixup)
          layout.dataBoundChunks.push_back(&c);
        else
          layout.dataChunks.push_back(&c);
        break;
      case NOS_CHUNK_ZERO:
        layout.zeroChunks.push_back(&c);
        break;
      case NOS_CHUNK_THREAD_DATA:
        layout.tlsDataChunks.push_back(&c);
        if (c.hasBoundFixup)
          layout.tlsTemplateInBound = true;
        break;
      case NOS_CHUNK_THREAD_ZERO:
        layout.tlsZeroChunks.push_back(&c);
        break;
      case NOS_CHUNK_CONSTRUCTORS:
        layout.ctorChunks.push_back(&c);
        break;
      case NOS_CHUNK_UNWIND:
        layout.unwindChunks.push_back(&c);
        break;
      case NOS_CHUNK_ATTACHED:
        layout.attachedChunks.push_back(&c);
        break;
      default:
        error(obj->path + ": unexpected chunk kind " + Twine(c.kind));
        return false;
      }
    }
  }

  // 4. Collect synthetic import slots & jmp stubs, and sorted exports.
  for (Symbol *sym : ctx.symtab->symbols) {
    if (!sym->referenced)
      continue;
    if (sym->isImported()) {
      if (sym->needsImportSlot)
        layout.importSlotSymbols.push_back(sym);
      if (sym->needsJmpStub)
        layout.jmpStubSymbols.push_back(sym);
    } else if (sym->isDefined() && sym->isExport() && sym->chunk &&
               sym->chunk->live && !sym->chunk->discarded) {
      ExportEntry ex;
      ex.name = sym->name;
      ex.shape = sym->shape;
      ex.sym = sym;
      layout.exports.push_back(ex);
    }
  }

  // Deterministic ordering for synthetic slots/stubs.
  auto symNameLess = [](const Symbol *a, const Symbol *b) {
    if (a->importLib != b->importLib)
      return utf8BytesLess(a->importLib, b->importLib);
    if (a->name != b->name)
      return utf8BytesLess(a->name, b->name);
    return utf8BytesLess(a->shape, b->shape);
  };
  std::sort(layout.importSlotSymbols.begin(), layout.importSlotSymbols.end(),
            symNameLess);
  std::sort(layout.jmpStubSymbols.begin(), layout.jmpStubSymbols.end(),
            symNameLess);

  // Sort EXPORTS by ascending (name, shape) byte order (docs/nos.md §3.5).
  std::sort(layout.exports.begin(), layout.exports.end(),
            [](const ExportEntry &a, const ExportEntry &b) {
              if (a.name != b.name)
                return utf8BytesLess(a.name, b.name);
              return utf8BytesLess(a.shape, b.shape);
            });
  DenseSet<std::pair<StringRef, StringRef>> exportKeySet;
  for (ExportEntry &ex : layout.exports) {
    auto [off, len] = layout.strings.add(ex.name);
    ex.nameOff = off;
    ex.nameBytes = len;
    auto [sOff, sLen] = layout.shapes.add(ex.shape);
    ex.shapeOff = sOff;
    ex.shapeBytes = sLen;
    exportKeySet.insert({ex.name, ex.shape});
  }

  // 5. Parse FORWARDS, DRIVER, DRIVER_RULES, KERNEL, CONSTRUCTORS, UNWIND,
  //    ATTACHED metadata chunks.
  DenseSet<std::pair<StringRef, StringRef>> forwardKeySet;
  for (const InputChunk *c : layout.forwardsChunks) {
    if (c->size % sizeof(nos_forward) != 0) {
      error(c->file->path + ": FORWARDS chunk size " + Twine(c->size) +
            " is not a multiple of sizeof(nos_forward)");
      return false;
    }
    const ObjectFile *obj = c->file;
    uint64_t count = c->size / sizeof(nos_forward);
    for (uint64_t i = 0; i < count; ++i) {
      nos_forward raw = readNosStruct<nos_forward>(
          c->data.data() + i * sizeof(nos_forward));
      if (!checkRange(raw.name, raw.name_bytes, obj->strings.size()) ||
          !checkRange(raw.library, raw.library_bytes, obj->strings.size()) ||
          !checkRange(raw.target, raw.target_bytes, obj->strings.size())) {
        error(obj->path + ": FORWARDS entry[" + Twine(i) +
              "] string out of bounds");
        return false;
      }
      if ((raw.shape & 7) != 0 || (raw.shape_bytes & 7) != 0 ||
          !checkRange(raw.shape, raw.shape_bytes, obj->shapes.size())) {
        error(obj->path + ": FORWARDS entry[" + Twine(i) +
              "] shape out of SHAPES bounds or unaligned");
        return false;
      }
      ForwardEntry fw;
      fw.name = obj->strings.slice(
          static_cast<size_t>(raw.name),
          static_cast<size_t>(raw.name + raw.name_bytes));
      fw.shape =
          raw.shape_bytes
              ? obj->shapes.slice(
                    static_cast<size_t>(raw.shape),
                    static_cast<size_t>(raw.shape + raw.shape_bytes))
              : StringRef();
      fw.library = obj->strings.slice(
          static_cast<size_t>(raw.library),
          static_cast<size_t>(raw.library + raw.library_bytes));
      fw.target = obj->strings.slice(
          static_cast<size_t>(raw.target),
          static_cast<size_t>(raw.target + raw.target_bytes));
      if (exportKeySet.contains({fw.name, fw.shape})) {
        error("symbol '" + fw.name + "' is both exported and forwarded");
        return false;
      }
      if (!forwardKeySet.insert({fw.name, fw.shape}).second) {
        error("duplicate forward declaration for '" + fw.name + "'");
        return false;
      }
      auto [nOff, nLen] = layout.strings.add(fw.name);
      auto [sOff, sLen] = layout.shapes.add(fw.shape);
      auto [lOff, lLen] = layout.strings.add(fw.library);
      auto [tOff, tLen] = layout.strings.add(fw.target);
      fw.nameOff = nOff;
      fw.nameBytes = nLen;
      fw.shapeOff = sOff;
      fw.shapeBytes = sLen;
      fw.libOff = lOff;
      fw.libBytes = lLen;
      fw.targetOff = tOff;
      fw.targetBytes = tLen;
      layout.forwards.push_back(fw);
    }
  }
  std::sort(layout.forwards.begin(), layout.forwards.end(),
            [](const ForwardEntry &a, const ForwardEntry &b) {
              if (a.name != b.name)
                return utf8BytesLess(a.name, b.name);
              return utf8BytesLess(a.shape, b.shape);
            });

  if (layout.driverChunks.size() > 1) {
    error("multiple NOS_CHUNK_DRIVER chunks in input");
    return false;
  }
  if (!layout.driverChunks.empty()) {
    const InputChunk *c = layout.driverChunks[0];
    const ObjectFile *obj = c->file;
    if (c->size < sizeof(nos_driver)) {
      error(obj->path + ": NOS_CHUNK_DRIVER chunk smaller than sizeof(nos_driver)");
      return false;
    }
    nos_driver raw = readNosStruct<nos_driver>(c->data.data());
    layout.hasDriver = true;
    layout.driverEntry.flags = raw.flags;
    if (raw.name_bytes == 0) {
      layout.driverEntry.name = layout.imageNameOff;
      layout.driverEntry.name_bytes = layout.imageNameBytes;
    } else if (c->size > sizeof(nos_driver) && raw.name >= sizeof(nos_driver) &&
               checkRange(raw.name, raw.name_bytes, c->size)) {
      StringRef s(reinterpret_cast<const char *>(c->data.data() + raw.name),
                  static_cast<size_t>(raw.name_bytes));
      auto [off, len] = layout.strings.add(s);
      layout.driverEntry.name = off;
      layout.driverEntry.name_bytes = len;
    } else if (checkRange(raw.name, raw.name_bytes, obj->strings.size())) {
      StringRef s = obj->strings.slice(
          static_cast<size_t>(raw.name),
          static_cast<size_t>(raw.name + raw.name_bytes));
      auto [off, len] = layout.strings.add(s);
      layout.driverEntry.name = off;
      layout.driverEntry.name_bytes = len;
    } else {
      error(obj->path + ": NOS_CHUNK_DRIVER name out of bounds");
      return false;
    }
  }

  for (const InputChunk *c : layout.driverRulesChunks) {
    layout.driverRulesBytes.insert(layout.driverRulesBytes.end(),
                                   c->data.begin(), c->data.end());
  }

  for (const InputChunk *c : layout.kernelChunks) {
    layout.kernelBytes.insert(layout.kernelBytes.end(), c->data.begin(),
                              c->data.end());
  }
  if (!layout.kernelBytes.empty() &&
      layout.kernelBytes.size() % sizeof(nos_kernel) != 0) {
    error("NOS_CHUNK_KERNEL data size is not a multiple of sizeof(nos_kernel)");
    return false;
  }

  std::sort(layout.ctorChunks.begin(), layout.ctorChunks.end(),
            [](const InputChunk *a, const InputChunk *b) {
              if (a->file->fileIndex != b->file->fileIndex)
                return a->file->fileIndex < b->file->fileIndex;
              return a->index < b->index;
            });

  for (const InputChunk *c : layout.ctorChunks) {
    if (c->size % sizeof(uint64_t) != 0) {
      error(c->file->path + ": CONSTRUCTORS chunk size is not a multiple of 8");
      return false;
    }
    layout.ctorCount += c->size / sizeof(uint64_t);
  }

  // Deduplicate (frame, saved[6]) into NOS_TABLE_UNWIND_DESCS (56 byte) while
  // recording each live 80-byte nos_obj_unwind source record.
  {
    using UnwindFrameKey = std::array<uint64_t, 1 + NOS_UNWIND_SAVED>;
    std::map<UnwindFrameKey, uint64_t> frameDescMap;
    for (const InputChunk *c : layout.unwindChunks) {
      if (c->size % sizeof(nos_obj_unwind) != 0) {
        error(c->file->path + ": UNWIND chunk size is not a multiple of 80");
        return false;
      }
      uint64_t recCount = c->size / sizeof(nos_obj_unwind);
      for (uint64_t i = 0; i < recCount; ++i) {
        if (!isUnwindRecordLive(c, i))
          continue;
        nos_obj_unwind raw = readNosStruct<nos_obj_unwind>(
            c->data.data() + i * sizeof(nos_obj_unwind));
        UnwindFrameKey key;
        key[0] = raw.frame;
        for (unsigned r = 0; r < NOS_UNWIND_SAVED; ++r)
          key[1 + r] = raw.saved[r];
        auto [it, inserted] = frameDescMap.try_emplace(
            key, static_cast<uint64_t>(layout.unwindDescs.size()));
        if (inserted) {
          nos_unwind_frame desc{};
          desc.frame = raw.frame;
          for (unsigned r = 0; r < NOS_UNWIND_SAVED; ++r)
            desc.saved[r] = raw.saved[r];
          layout.unwindDescs.push_back(desc);
        }
        layout.liveUnwindRecords.push_back({c, i, it->second});
      }
    }
    layout.unwindCount = static_cast<uint64_t>(layout.liveUnwindRecords.size());
  }

  for (const InputChunk *c : layout.attachedChunks) {
    AttachedEntry ae;
    ae.data = c->data;
    ae.align = std::max<uint64_t>(c->align, 8);
    auto [off, len] = layout.strings.add(c->name);
    ae.nameOff = off;
    ae.nameBytes = len;
    layout.attached.push_back(ae);
  }
  for (const AttachedFile &af : ctx.attachedFiles) {
    AttachedEntry ae;
    ae.data = ArrayRef<uint8_t>(
        reinterpret_cast<const uint8_t *>(af.mb.getBufferStart()),
        af.mb.getBufferSize());
    ae.align = 8;
    auto [off, len] = layout.strings.add(af.name);
    ae.nameOff = off;
    ae.nameBytes = len;
    layout.attached.push_back(ae);
  }

  // 6. Lay out TLS block (relative to TLS block start 0).
  layout.hasTls = !layout.tlsDataChunks.empty() ||
                  !layout.tlsZeroChunks.empty() || anyThreadIndexReloc;
  if (layout.hasTls &&
      (ctx.arg.kind == OutputKind::Kernel ||
       ctx.arg.kind == OutputKind::Driver)) {
    error("thread-local storage is not supported in --kind=kernel or --kind=driver");
    return false;
  }
  if (layout.hasTls) {
    layout.tlsAlign = 1;
    uint64_t tlsCursor = 0;
    for (InputChunk *c : layout.tlsDataChunks) {
      layout.tlsAlign = std::max(layout.tlsAlign, c->align);
      if (!checkedAlignTo(tlsCursor, c->align, tlsCursor)) {
        error("TLS layout overflow");
        return false;
      }
      c->regionRelOffset = tlsCursor;
      c->outputOffset = tlsCursor; // TLS block offset
      if (!checkedAdd(tlsCursor, c->size, tlsCursor)) {
        error("TLS layout overflow");
        return false;
      }
    }
    layout.tlsFileBytes = tlsCursor;
    for (InputChunk *c : layout.tlsZeroChunks) {
      layout.tlsAlign = std::max(layout.tlsAlign, c->align);
      if (!checkedAlignTo(tlsCursor, c->align, tlsCursor)) {
        error("TLS layout overflow");
        return false;
      }
      c->regionRelOffset = tlsCursor;
      c->outputOffset = tlsCursor; // TLS block offset
      if (!checkedAdd(tlsCursor, c->size, tlsCursor)) {
        error("TLS layout overflow");
        return false;
      }
    }
    if (!checkedAlignTo(tlsCursor, layout.tlsAlign, layout.tlsTotalBytes)) {
      error("TLS total size overflow");
      return false;
    }
    layout.needsThreadIndex =
        anyThreadIndexReloc || (ctx.arg.kind != OutputKind::Program);
  }

  // 7. Lay out internal region-relative offsets for CODE, BOUND, DATA,
  //    DATA_BOUND, ZERO (completely independent of CONSTANT's size).

  // 7a. CODE: live CODE chunks + 6-byte `jmp [rip + slot]` stubs.
  {
    uint64_t cur = 0;
    for (InputChunk *c : layout.codeChunks) {
      if (!checkedAlignTo(cur, c->align, cur)) {
        error("CODE region overflow");
        return false;
      }
      c->regionRelOffset = cur;
      if (!checkedAdd(cur, c->size, cur)) {
        error("CODE region overflow");
        return false;
      }
    }
    if (!layout.jmpStubSymbols.empty()) {
      if (!checkedAlignTo(cur, 16, cur)) {
        error("CODE region overflow");
        return false;
      }
      for (Symbol *sym : layout.jmpStubSymbols) {
        sym->jmpStubOffset = cur; // Temporarily CODE-relative
        if (!checkedAdd(cur, 6, cur)) {
          error("CODE region overflow");
          return false;
        }
      }
    }
    layout.codeContentBytes = cur;
  }

  // 7b. BOUND: synthetic 8-byte import slots + synthetic 8-byte thread_index
  //     + CONSTANT chunks with fixups + TLS template (if it has fixups).
  {
    uint64_t cur = 0;
    for (Symbol *sym : layout.importSlotSymbols) {
      cur = alignToU64(cur, 8);
      sym->importSlotOffset = cur; // Temporarily BOUND-relative
      if (!checkedAdd(cur, 8, cur)) {
        error("BOUND region overflow");
        return false;
      }
      ImportEntry ie;
      ie.library = sym->importLib;
      ie.name = sym->name;
      ie.shape = sym->shape;
      auto [nOff, nLen] = layout.strings.add(sym->name);
      auto [sOff, sLen] = layout.shapes.add(sym->shape);
      ie.nameOff = nOff;
      ie.nameBytes = nLen;
      ie.shapeOff = sOff;
      ie.shapeBytes = sLen;
      ie.region = FixupRegion::Bound;
      ie.regionRelOffset = sym->importSlotOffset;
      ie.addend = 0;
      ie.flags = sym->importFlags;
      layout.imports.push_back(ie);
    }

    if (layout.needsThreadIndex) {
      cur = alignToU64(cur, 8);
      layout.threadIndexRelOffset = cur;
      if (!checkedAdd(cur, 8, cur)) {
        error("BOUND region overflow");
        return false;
      }
    }

    for (InputChunk *c : layout.boundChunks) {
      if (!checkedAlignTo(cur, c->align, cur)) {
        error("BOUND region overflow");
        return false;
      }
      c->regionRelOffset = cur;
      if (!checkedAdd(cur, c->size, cur)) {
        error("BOUND region overflow");
        return false;
      }
    }

    if (layout.hasTls && layout.tlsFileBytes > 0 && layout.tlsTemplateInBound) {
      if (!checkedAlignTo(cur, layout.tlsAlign, cur)) {
        error("BOUND region overflow");
        return false;
      }
      layout.tlsTemplateRelOffset = cur;
      if (!checkedAdd(cur, layout.tlsFileBytes, cur)) {
        error("BOUND region overflow");
        return false;
      }
    }
    layout.boundContentBytes = cur;
  }

  // 7c. DATA: DATA chunks without fixups.
  {
    uint64_t cur = 0;
    for (InputChunk *c : layout.dataChunks) {
      if (!checkedAlignTo(cur, c->align, cur)) {
        error("DATA region overflow");
        return false;
      }
      c->regionRelOffset = cur;
      if (!checkedAdd(cur, c->size, cur)) {
        error("DATA region overflow");
        return false;
      }
    }
    layout.dataContentBytes = cur;
  }

  // 7d. DATA_BOUND: DATA chunks with fixups.
  {
    uint64_t cur = 0;
    for (InputChunk *c : layout.dataBoundChunks) {
      if (!checkedAlignTo(cur, c->align, cur)) {
        error("DATA_BOUND region overflow");
        return false;
      }
      c->regionRelOffset = cur;
      if (!checkedAdd(cur, c->size, cur)) {
        error("DATA_BOUND region overflow");
        return false;
      }
    }
    layout.dataBoundContentBytes = cur;
  }

  // 7e. ZERO: zero-initialized chunks.
  {
    uint64_t cur = 0;
    for (InputChunk *c : layout.zeroChunks) {
      if (!checkedAlignTo(cur, c->align, cur)) {
        error("ZERO region overflow");
        return false;
      }
      c->regionRelOffset = cur;
      if (!checkedAdd(cur, c->size, cur)) {
        error("ZERO region overflow");
        return false;
      }
    }
    layout.zeroContentBytes = cur;
  }

  // 8. Scan fixup chunks (BOUND, DATA_BOUND, and relocated TLS template) to:
  //    - collect data-embedded ABSOLUTE64 imports (docs/nos.md §3.4),
  //    - count aligned vs unaligned internal address fixups for ADDRESS_MAP /
  //      ADDRESS_LIST sizing.
  auto scanFixupChunk = [&](const InputChunk *c, FixupRegion region,
                            uint64_t baseRel) {
    for (const nos_relocation &r : c->relocs) {
      if (r.kind != NOS_RELOC_ABSOLUTE64)
        continue;
      const uint64_t siteRel = baseRel + r.offset;
      Symbol *impSym = nullptr;
      if (isRelocTargetImported(c, r, impSym)) {
        ImportEntry ie;
        ie.library = impSym->importLib;
        ie.name = impSym->name;
        ie.shape = impSym->shape;
        auto [nOff, nLen] = layout.strings.add(impSym->name);
        auto [sOff, sLen] = layout.shapes.add(impSym->shape);
        ie.nameOff = nOff;
        ie.nameBytes = nLen;
        ie.shapeOff = sOff;
        ie.shapeBytes = sLen;
        ie.region = region;
        ie.regionRelOffset = siteRel;
        ie.addend = r.addend;
        ie.flags = impSym->importFlags;
        layout.imports.push_back(ie);
        continue;
      }

      if (siteRel % 8 == 0) {
        if (region == FixupRegion::Bound)
          layout.boundAlignedFixupCount++;
        else
          layout.dataBoundAlignedFixupCount++;
      } else {
        layout.unalignedFixupCount++;
      }
    }
  };

  for (const InputChunk *c : layout.boundChunks)
    scanFixupChunk(c, FixupRegion::Bound, c->regionRelOffset);
  if (layout.hasTls && layout.tlsFileBytes > 0 && layout.tlsTemplateInBound) {
    for (const InputChunk *c : layout.tlsDataChunks)
      scanFixupChunk(c, FixupRegion::Bound,
                     layout.tlsTemplateRelOffset + c->regionRelOffset);
  }
  for (const InputChunk *c : layout.dataBoundChunks)
    scanFixupChunk(c, FixupRegion::DataBound, c->regionRelOffset);

  // Group and sort IMPORTS by library name, building LIBRARIES entries.
  std::sort(layout.imports.begin(), layout.imports.end(),
            [](const ImportEntry &a, const ImportEntry &b) {
              if (a.library != b.library)
                return utf8BytesLess(a.library, b.library);
              if (a.region != b.region)
                return static_cast<uint8_t>(a.region) <
                       static_cast<uint8_t>(b.region);
              if (a.regionRelOffset != b.regionRelOffset)
                return a.regionRelOffset < b.regionRelOffset;
              if (a.name != b.name)
                return utf8BytesLess(a.name, b.name);
              return utf8BytesLess(a.shape, b.shape);
            });

  for (size_t i = 0; i < layout.imports.size();) {
    size_t j = i + 1;
    while (j < layout.imports.size() &&
           layout.imports[j].library == layout.imports[i].library)
      ++j;
    nos_library lib{};
    auto [lOff, lLen] = layout.strings.add(layout.imports[i].library);
    lib.name = lOff;
    lib.name_bytes = lLen;
    lib.import_first = static_cast<uint64_t>(i);
    lib.import_count = static_cast<uint64_t>(j - i);
    layout.libraries.push_back(lib);
    i = j;
  }

  // 9. Compute exact ADDRESS_MAP and ADDRESS_LIST byte sizes.
  uint64_t mapEntryCount =
      (layout.boundAlignedFixupCount > 0 ? 1 : 0) +
      (layout.dataBoundAlignedFixupCount > 0 ? 1 : 0);
  if (mapEntryCount > 0) {
    uint64_t sz = sizeof(uint64_t) + mapEntryCount * sizeof(nos_address_map);
    if (layout.boundAlignedFixupCount > 0) {
      sz = alignToU64(sz, 8);
      uint64_t words = alignToU64(layout.boundContentBytes, 8) / 8;
      sz += (words + 7) / 8;
    }
    if (layout.dataBoundAlignedFixupCount > 0) {
      sz = alignToU64(sz, 8);
      uint64_t words = alignToU64(layout.dataBoundContentBytes, 8) / 8;
      sz += (words + 7) / 8;
    }
    layout.addressMapBytes = sz;
  }
  layout.addressListBytes = layout.unalignedFixupCount * sizeof(uint64_t);

  // 10. Determine region count and table count so we can lay out CONSTANT from
  //     offset 0 cleanly in a single pass.
  uint64_t regionCount = 1; // CONSTANT is always present at offset 0
  if (layout.codeContentBytes > 0)
    regionCount++;
  if (layout.boundContentBytes > 0)
    regionCount++;
  if (layout.dataContentBytes > 0)
    regionCount++;
  if (layout.dataBoundContentBytes > 0)
    regionCount++;
  if (layout.zeroContentBytes > 0)
    regionCount++;

  uint64_t tableCount = 0;
  if (!layout.strings.empty())
    tableCount++;
  if (!layout.shapes.empty())
    tableCount++;
  if (layout.addressMapBytes > 0)
    tableCount++;
  if (layout.addressListBytes > 0)
    tableCount++;
  if (!layout.libraries.empty())
    tableCount++;
  if (!layout.imports.empty())
    tableCount++;
  if (!layout.exports.empty())
    tableCount += 2; // EXPORTS + EXPORT_INDEX
  if (!layout.forwards.empty())
    tableCount++;
  if (layout.hasTls)
    tableCount++;
  if (layout.ctorCount > 0)
    tableCount++;
  if (layout.unwindCount > 0)
    tableCount++;
  if (!layout.unwindDescs.empty())
    tableCount++;
  if (layout.hasDriver)
    tableCount++;
  if (!layout.driverRulesBytes.empty())
    tableCount++;
  if (!layout.kernelBytes.empty())
    tableCount++;
  if (!layout.attached.empty())
    tableCount++;

  // Lay out CONSTANT starting at offset 0.
  uint64_t cur = sizeof(nos_image_head);

  if (!layout.features.empty()) {
    cur = alignToU64(cur, 8);
    layout.featuresOffset = cur;
    cur += static_cast<uint64_t>(layout.features.size()) * sizeof(uint64_t);
  }

  cur = alignToU64(cur, 8);
  layout.regionsOffset = cur;
  cur += regionCount * sizeof(nos_region);

  if (tableCount > 0) {
    cur = alignToU64(cur, 8);
    layout.tablesOffset = cur;
    cur += tableCount * sizeof(nos_table);
  }

  auto placeTable = [&](uint64_t kind, uint64_t bytes, uint64_t entryBytes,
                        uint64_t flags, uint64_t align,
                        uint64_t &outOff) {
    cur = alignToU64(cur, align);
    outOff = cur;
    cur += bytes;
    nos_table t{};
    t.kind = kind;
    t.offset = outOff;
    t.bytes = bytes;
    t.entry_bytes = entryBytes;
    t.flags = flags;
    layout.tables.push_back(t);
  };

  if (!layout.strings.empty())
    placeTable(NOS_TABLE_STRINGS, layout.strings.size(), 0, 0, 1,
               layout.stringsTableOffset);
  if (!layout.shapes.empty())
    placeTable(NOS_TABLE_SHAPES, layout.shapes.size(), 0, 0, 8,
               layout.shapesTableOffset);
  if (layout.addressMapBytes > 0)
    placeTable(NOS_TABLE_ADDRESS_MAP, layout.addressMapBytes, 0, 0, 8,
               layout.addressMapOffset);
  if (layout.addressListBytes > 0)
    placeTable(NOS_TABLE_ADDRESS_LIST, layout.addressListBytes,
               sizeof(uint64_t), 0, 8, layout.addressListOffset);
  if (!layout.libraries.empty())
    placeTable(NOS_TABLE_LIBRARIES,
               static_cast<uint64_t>(layout.libraries.size()) *
                   sizeof(nos_library),
               sizeof(nos_library), 0, 8, layout.librariesTableOffset);
  if (!layout.imports.empty())
    placeTable(NOS_TABLE_IMPORTS,
               static_cast<uint64_t>(layout.imports.size()) *
                   sizeof(nos_import),
               sizeof(nos_import), 0, 8, layout.importsTableOffset);
  if (!layout.exports.empty()) {
    placeTable(NOS_TABLE_EXPORTS,
               static_cast<uint64_t>(layout.exports.size()) *
                   sizeof(nos_export),
               sizeof(nos_export), 0, 8, layout.exportsTableOffset);
    placeTable(NOS_TABLE_EXPORT_INDEX,
               static_cast<uint64_t>(layout.exports.size()) *
                   sizeof(nos_export_index),
               sizeof(nos_export_index), 0, 8, layout.exportIndexTableOffset);
  }
  if (!layout.forwards.empty())
    placeTable(NOS_TABLE_FORWARDS,
               static_cast<uint64_t>(layout.forwards.size()) *
                   sizeof(nos_forward),
               sizeof(nos_forward), 0, 8, layout.forwardsTableOffset);
  if (layout.hasTls)
    placeTable(NOS_TABLE_THREAD, sizeof(nos_thread), sizeof(nos_thread), 0, 8,
               layout.threadTableOffset);
  if (layout.ctorCount > 0)
    placeTable(NOS_TABLE_CONSTRUCTORS, layout.ctorCount * sizeof(uint64_t),
               sizeof(uint64_t), 0, 8, layout.constructorsTableOffset);
  if (layout.unwindCount > 0)
    placeTable(NOS_TABLE_UNWIND, layout.unwindCount * sizeof(nos_unwind),
               sizeof(nos_unwind), 0, 8, layout.unwindTableOffset);
  if (!layout.unwindDescs.empty())
    placeTable(NOS_TABLE_UNWIND_DESCS,
               static_cast<uint64_t>(layout.unwindDescs.size()) *
                   sizeof(nos_unwind_frame),
               sizeof(nos_unwind_frame), 0, 8, layout.unwindDescsTableOffset);
  if (layout.hasDriver)
    placeTable(NOS_TABLE_DRIVER, sizeof(nos_driver), sizeof(nos_driver),
               NOS_TABLE_REQUIRED, 8, layout.driverTableOffset);
  if (!layout.driverRulesBytes.empty())
    placeTable(NOS_TABLE_DRIVER_RULES,
               static_cast<uint64_t>(layout.driverRulesBytes.size()), 0,
               NOS_TABLE_REQUIRED, 8, layout.driverRulesTableOffset);
  if (!layout.kernelBytes.empty())
    placeTable(NOS_TABLE_KERNEL,
               static_cast<uint64_t>(layout.kernelBytes.size()),
               sizeof(nos_kernel), NOS_TABLE_REQUIRED, 8,
               layout.kernelTableOffset);

  // Place read-only CONSTANT user chunks after the mapped metadata tables.
  for (InputChunk *c : layout.constantChunks) {
    if (!checkedAlignTo(cur, c->align, cur)) {
      error("CONSTANT region overflow");
      return false;
    }
    c->regionRelOffset = cur;
    c->outputOffset = cur;
    if (!checkedAdd(cur, c->size, cur)) {
      error("CONSTANT region overflow");
      return false;
    }
  }

  // Place non-relocated TLS template in CONSTANT if present.
  if (layout.hasTls && layout.tlsFileBytes > 0 && !layout.tlsTemplateInBound) {
    if (!checkedAlignTo(cur, layout.tlsAlign, cur)) {
      error("CONSTANT region overflow");
      return false;
    }
    layout.tlsTemplateRelOffset = cur;
    layout.tlsTemplateOffset = cur;
    if (!checkedAdd(cur, layout.tlsFileBytes, cur)) {
      error("CONSTANT region overflow");
      return false;
    }
  }

  // 11. Page-align all 6 regions so file offset == memory offset (docs/nos.md §3.2).
  layout.constantOffset = 0;
  if (!checkedAlignTo(cur, NOS_PAGE_BYTES, layout.constantSize)) {
    error("CONSTANT region page alignment overflow");
    return false;
  }
  layout.regions.push_back(
      {NOS_REGION_CONSTANT, layout.constantOffset, layout.constantSize});

  uint64_t imgCursor = layout.constantSize;

  if (layout.codeContentBytes > 0) {
    layout.codeOffset = imgCursor;
    if (!checkedAlignTo(layout.codeContentBytes, NOS_PAGE_BYTES,
                        layout.codeSize) ||
        !checkedAdd(imgCursor, layout.codeSize, imgCursor)) {
      error("CODE region overflow");
      return false;
    }
    layout.regions.push_back(
        {NOS_REGION_CODE, layout.codeOffset, layout.codeSize});
    for (InputChunk *c : layout.codeChunks)
      c->outputOffset = layout.codeOffset + c->regionRelOffset;
    for (Symbol *sym : layout.jmpStubSymbols)
      sym->jmpStubOffset = layout.codeOffset + sym->jmpStubOffset;
  }

  if (layout.boundContentBytes > 0) {
    layout.boundOffset = imgCursor;
    if (!checkedAlignTo(layout.boundContentBytes, NOS_PAGE_BYTES,
                        layout.boundSize) ||
        !checkedAdd(imgCursor, layout.boundSize, imgCursor)) {
      error("BOUND region overflow");
      return false;
    }
    layout.regions.push_back(
        {NOS_REGION_BOUND, layout.boundOffset, layout.boundSize});
    for (Symbol *sym : layout.importSlotSymbols)
      sym->importSlotOffset = layout.boundOffset + sym->importSlotOffset;
    if (layout.needsThreadIndex)
      layout.threadIndexOffset = layout.boundOffset + layout.threadIndexRelOffset;
    for (InputChunk *c : layout.boundChunks)
      c->outputOffset = layout.boundOffset + c->regionRelOffset;
    if (layout.hasTls && layout.tlsFileBytes > 0 && layout.tlsTemplateInBound)
      layout.tlsTemplateOffset = layout.boundOffset + layout.tlsTemplateRelOffset;
  }

  if (layout.dataContentBytes > 0) {
    layout.dataOffset = imgCursor;
    if (!checkedAlignTo(layout.dataContentBytes, NOS_PAGE_BYTES,
                        layout.dataSize) ||
        !checkedAdd(imgCursor, layout.dataSize, imgCursor)) {
      error("DATA region overflow");
      return false;
    }
    layout.regions.push_back(
        {NOS_REGION_DATA, layout.dataOffset, layout.dataSize});
    for (InputChunk *c : layout.dataChunks)
      c->outputOffset = layout.dataOffset + c->regionRelOffset;
  }

  if (layout.dataBoundContentBytes > 0) {
    layout.dataBoundOffset = imgCursor;
    if (!checkedAlignTo(layout.dataBoundContentBytes, NOS_PAGE_BYTES,
                        layout.dataBoundSize) ||
        !checkedAdd(imgCursor, layout.dataBoundSize, imgCursor)) {
      error("DATA_BOUND region overflow");
      return false;
    }
    layout.regions.push_back(
        {NOS_REGION_DATA_BOUND, layout.dataBoundOffset, layout.dataBoundSize});
    for (InputChunk *c : layout.dataBoundChunks)
      c->outputOffset = layout.dataBoundOffset + c->regionRelOffset;
  }

  // Finalize ImportEntry::targetOffset now that BOUND and DATA_BOUND bases are known.
  for (ImportEntry &ie : layout.imports) {
    const uint64_t base =
        (ie.region == FixupRegion::Bound) ? layout.boundOffset
                                          : layout.dataBoundOffset;
    ie.targetOffset = base + ie.regionRelOffset;
  }

  layout.imageBytes = imgCursor;

  if (layout.zeroContentBytes > 0) {
    layout.zeroOffset = layout.imageBytes;
    if (!checkedAlignTo(layout.zeroContentBytes, NOS_PAGE_BYTES,
                        layout.zeroSize)) {
      error("ZERO region overflow");
      return false;
    }
    layout.regions.push_back(
        {NOS_REGION_ZERO, layout.zeroOffset, layout.zeroSize});
    for (InputChunk *c : layout.zeroChunks)
      c->outputOffset = layout.zeroOffset + c->regionRelOffset;
  }

  // 12. Place UNMAPPED ATTACHED table and payloads strictly after imageBytes.
  uint64_t fileCursor = layout.imageBytes;
  if (!layout.attached.empty()) {
    fileCursor = alignToU64(fileCursor, 8);
    layout.attachedTableOffset = fileCursor;
    const uint64_t attachedTblBytes =
        static_cast<uint64_t>(layout.attached.size()) * sizeof(nos_attached);
    if (!checkedAdd(fileCursor, attachedTblBytes, fileCursor)) {
      error("ATTACHED table overflow");
      return false;
    }

    nos_table t{};
    t.kind = NOS_TABLE_ATTACHED;
    t.offset = layout.attachedTableOffset;
    t.bytes = attachedTblBytes;
    t.entry_bytes = sizeof(nos_attached);
    t.flags = NOS_TABLE_UNMAPPED;
    layout.tables.push_back(t);

    for (AttachedEntry &ae : layout.attached) {
      uint64_t align = std::max<uint64_t>(ae.align, 8);
      if (!checkedAlignTo(fileCursor, align, fileCursor)) {
        error("ATTACHED data overflow");
        return false;
      }
      ae.fileOffset = fileCursor;
      if (!checkedAdd(fileCursor, static_cast<uint64_t>(ae.data.size()),
                      fileCursor)) {
        error("ATTACHED data overflow");
        return false;
      }
    }
  }

  layout.fileBytes = fileCursor;
  return true;
}

} // namespace lld::nos
