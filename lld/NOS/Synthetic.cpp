//===- Synthetic.cpp ------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Synthetic.h"
#include "InputFiles.h"
#include "Relocations.h"
#include "Symbols.h"
#include "lld/Common/ErrorHandler.h"
#include "lld/Common/Memory.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/MathExtras.h"
#include <map>
#include <tuple>

using namespace llvm;
using namespace llvm::support::endian;

namespace lld::nos {

//===----------------------------------------------------------------------===//
// スロット
//===----------------------------------------------------------------------===//

uint32_t SlotsChunk::add(Symbol *s) {
  if (s->slot == noIndex) {
    s->slot = symbols.size();
    symbols.push_back(s);
    size = 8 * symbols.size();
  }
  return s->slot;
}

uint64_t SlotsChunk::slotAddress(const Symbol &s) const {
  return address + 8ull * s.slot;
}

void SlotsChunk::write(ChunkWriter &w, uint8_t *buf) const {
  for (size_t i = 0; i < symbols.size(); i++) {
    const Symbol &s = *symbols[i];
    uint64_t value = 0;
    switch (classify(w.ctx, s)) {
    case Target::Image:
      value = imageAddress(s);
      w.baseRelocations.push_back(address + 8 * i);
      break;
    case Target::Absolute:
      value = s.value;
      break;
    case Target::WeakZero:
    case Target::Import: // マップする側が書く
      break;
    case Target::Tls:
      value = threadPointerOffset(w.ctx, s);
      break;
    case Target::Unmapped:
    case Target::Removed:
    case Target::Missing:
      llvm_unreachable("走査で拒否したスロット");
    }
    write64le(buf + 8 * i, value);
  }
}

//===----------------------------------------------------------------------===//
// サンク
//===----------------------------------------------------------------------===//

uint32_t ThunksChunk::add(Symbol *s) {
  if (s->thunk == noIndex) {
    s->thunk = symbols.size();
    symbols.push_back(s);
    size = thunkBytes * symbols.size();
  }
  return s->thunk;
}

uint64_t ThunksChunk::thunkAddress(const Symbol &s) const {
  return address + thunkBytes * s.thunk;
}

void ThunksChunk::write(ChunkWriter &, uint8_t *buf) const {
  for (size_t i = 0; i < symbols.size(); i++) {
    uint8_t *t = buf + thunkBytes * i;
    uint64_t next = address + thunkBytes * i + 6;
    int64_t disp = int64_t(slots.slotAddress(*symbols[i]) - next);
    if (disp != int64_t(int32_t(disp)))
      error("インポート " + symbols[i]->name +
            " のサンクからスロットまでが 32 bit に収まらない");
    t[0] = 0xff; // jmp [rip + disp32]
    t[1] = 0x25;
    write32le(t + 2, uint32_t(disp));
    t[6] = 0xcc;
    t[7] = 0xcc;
  }
}

//===----------------------------------------------------------------------===//
// TLS のディスクリプター
//===----------------------------------------------------------------------===//

uint32_t DescriptorsChunk::add(Symbol *s) {
  if (s->descriptor == noIndex) {
    s->descriptor = symbols.size();
    symbols.push_back(s);
    size = 16 * symbols.size();
  }
  return s->descriptor;
}

uint64_t DescriptorsChunk::descriptorAddress(const Symbol &s) const {
  return address + 16ull * s.descriptor;
}

void DescriptorsChunk::write(ChunkWriter &w, uint8_t *buf) const {
  bool defined = classify(w.ctx, resolver) == Target::Image;
  uint64_t function = defined ? imageAddress(resolver) : 0;
  for (size_t i = 0; i < symbols.size(); i++) {
    write64le(buf + 16 * i, function);
    write64le(buf + 16 * i + 8, 0);
    if (defined)
      w.baseRelocations.push_back(address + 16 * i);
  }
}

//===----------------------------------------------------------------------===//
// MERGE
//===----------------------------------------------------------------------===//

// STRINGS の要素の終わり：entryBytes の大きさの 0 の要素の後。
static uint64_t stringEnd(ArrayRef<uint8_t> d, uint64_t at, uint32_t width) {
  for (uint64_t i = at; i + width <= d.size(); i += width)
    if (llvm::all_of(d.slice(i, width), [](uint8_t b) { return b == 0; }))
      return i + width;
  return d.size();
}

void MergedChunk::add(Section *sec) {
  sec->merged = this;
  std::vector<Piece> &map = pieces[sec];
  ArrayRef<uint8_t> d = sec->data;
  uint64_t align = uint64_t(1) << alignShift;
  for (uint64_t at = 0; at < d.size();) {
    uint64_t end = strings ? stringEnd(d, at, entryBytes) : at + entryBytes;
    StringRef piece = toStringRef(d.slice(at, end - at));
    auto [it, inserted] = unique.try_emplace(CachedHashStringRef(piece), 0);
    if (inserted) {
      it->second = alignTo(size, align);
      contents.push_back(piece);
      offsets.push_back(it->second);
      size = it->second + piece.size();
    }
    map.push_back({at, it->second});
    at = end;
  }
}

uint64_t MergedChunk::outputAddress(const Section *sec, uint64_t offset) const {
  const std::vector<Piece> &map = pieces.find(sec)->second;
  auto it = llvm::partition_point(
      map, [&](const Piece &p) { return p.input <= offset; });
  if (it == map.begin())
    return address + offset; // 空のセクション
  --it;
  return address + it->output + (offset - it->input);
}

void MergedChunk::write(ChunkWriter &, uint8_t *buf) const {
  std::memset(buf, 0, size);
  for (size_t i = 0; i < contents.size(); i++)
    std::memcpy(buf + offsets[i], contents[i].data(), contents[i].size());
}

// STRINGS のセクションの中身は、終わりの 0 の要素で終わる。
static bool stringsTerminated(const Section &sec) {
  ArrayRef<uint8_t> d = sec.data;
  if (d.empty())
    return true;
  if (d.size() % sec.entryBytes)
    return false;
  return llvm::all_of(d.take_back(sec.entryBytes),
                      [](uint8_t b) { return b == 0; });
}

void mergeSections(Ctx &ctx) {
  std::map<std::tuple<bool, uint32_t, uint32_t>, MergedChunk *> chunks;
  for (ObjectFile *f : ctx.objects) {
    for (Section *sec : f->sections) {
      if (!sec->live || sec->role != NOS_ROLE_CONSTANT ||
          !(sec->flags & NOS_SECTION_MERGE) || !sec->relocs.empty() ||
          sec->array)
        continue;
      bool strings = sec->flags & NOS_SECTION_STRINGS;
      if (strings && !stringsTerminated(*sec)) {
        error(sec->where(0) + "：STRINGS のセクションが 0 の要素で終わらない");
        continue;
      }
      MergedChunk *&chunk = chunks[{strings, sec->entryBytes, sec->alignShift}];
      if (!chunk) {
        chunk = make<MergedChunk>(strings, sec->entryBytes, sec->alignShift);
        ctx.merged.push_back(chunk);
      }
      chunk->add(sec);
    }
  }
}

} // namespace lld::nos
