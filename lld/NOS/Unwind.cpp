//===- Unwind.cpp ---------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .eh_frame の形の記録：長さ（4 byte。0xffffffff なら続く 8 byte が長さ）、
// CIE では 0、FDE では CIE ポインター（この欄から CIE の先頭までの差）、FDE の
// 次の欄が pc_begin（関数の先頭。リロケーションで指す）。長さが 0 の記録で
// 終わる。
//
//===----------------------------------------------------------------------===//

#include "Unwind.h"
#include "InputFiles.h"
#include "Relocations.h"
#include "Symbols.h"
#include "lld/Common/ErrorHandler.h"
#include "lld/Common/Memory.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/Endian.h"
#include <map>

using namespace llvm;
using namespace llvm::support::endian;

namespace lld::nos {

namespace {
struct UnwindParser {
  Section &sec;
  UnwindSection *u;
  size_t cursor = 0; // 次に見るリロケーション

  bool fail(uint64_t at, const Twine &why) const {
    error(sec.where(at) + "：" + why);
    return false;
  }
  bool parseRecord(uint64_t &off);
  bool linkFde(UnwindRecord &rec, uint32_t id);
};
} // namespace

// FDE の CIE と pc_begin のリロケーションを決める。
bool UnwindParser::linkFde(UnwindRecord &rec, uint32_t id) {
  uint64_t field = rec.offset + rec.headerBytes;
  if (id > field)
    return fail(rec.offset, "CIE ポインターがセクションの外を指す");
  uint64_t cieOffset = field - id;
  auto it = llvm::partition_point(
      u->records, [&](const UnwindRecord &r) { return r.offset < cieOffset; });
  if (it == u->records.end() || it->offset != cieOffset || !it->isCie)
    return fail(rec.offset, "CIE ポインターが CIE を指さない");
  rec.cie = it - u->records.begin();
  rec.pcBegin = UINT32_MAX;
  for (uint32_t i = rec.relocFirst; i < rec.relocFirst + rec.relocCount; i++) {
    if (sec.relocs[i].offset == field)
      return fail(rec.offset, "CIE ポインターにリロケーションがある");
    if (sec.relocs[i].offset == field + 4 && rec.pcBegin == UINT32_MAX)
      rec.pcBegin = i;
  }
  if (rec.pcBegin == UINT32_MAX)
    return fail(rec.offset, "FDE の pc_begin にリロケーションが無い");
  return true;
}

bool UnwindParser::parseRecord(uint64_t &off) {
  ArrayRef<uint8_t> d = sec.data;
  uint64_t len = read32le(d.data() + off);
  uint32_t header = 4;
  if (len == 0xffffffffu) {
    if (d.size() - off < 12)
      return fail(off, "64 bit の長さの欄が途中で終わる");
    len = read64le(d.data() + off + 4);
    header = 12;
  }
  if (len < 4 || len > d.size() - off - header)
    return fail(off, "記録の長さがセクションの外");
  UnwindRecord rec;
  rec.offset = off;
  rec.size = header + len;
  rec.headerBytes = header;
  uint32_t id = read32le(d.data() + off + header);
  rec.isCie = id == 0;
  if (cursor < sec.relocs.size() && sec.relocs[cursor].offset < off)
    return fail(sec.relocs[cursor].offset, "記録の外のリロケーション");
  rec.relocFirst = cursor;
  while (cursor < sec.relocs.size() &&
         sec.relocs[cursor].offset < off + rec.size)
    cursor++;
  rec.relocCount = cursor - rec.relocFirst;
  rec.cie = 0;
  rec.pcBegin = 0;
  if (!rec.isCie && !linkFde(rec, id))
    return false;
  u->records.push_back(rec);
  off += rec.size;
  return true;
}

UnwindSection *parseUnwind(Section &sec) {
  auto *u = make<UnwindSection>();
  u->section = &sec;
  UnwindParser p{sec, u};
  uint64_t off = 0;
  while (off < sec.data.size()) {
    if (sec.data.size() - off < 4) {
      p.fail(off, "記録の長さの欄が途中で終わる");
      return nullptr;
    }
    if (read32le(sec.data.data() + off) == 0) // 終わりの記録
      break;
    if (!p.parseRecord(off))
      return nullptr;
  }
  if (p.cursor != sec.relocs.size()) {
    p.fail(sec.relocs[p.cursor].offset, "記録の外のリロケーション");
    return nullptr;
  }
  return u;
}

void attachFdes(Ctx &ctx) {
  for (ObjectFile *f : ctx.objects) {
    for (Section *sec : f->sections) {
      if (!sec->unwind || sec->discarded)
        continue;
      std::vector<UnwindRecord> &records = sec->unwind->records;
      for (uint32_t i = 0; i < records.size(); i++) {
        if (records[i].isCie)
          continue;
        const Symbol &s = *sec->relocs[records[i].pcBegin].sym;
        if (s.kind != Symbol::Kind::Defined || s.section->discarded)
          continue; // 関数がイメージに無い FDE は残らない
        if (s.section->role != NOS_ROLE_CODE) {
          error(sec->where(records[i].offset) +
                "：FDE の関数が CODE のセクションにない（" + s.describe() +
                "）");
          continue;
        }
        s.section->fdes.push_back({sec->unwind, i});
      }
    }
  }
}

// 同じ中身とリロケーションの CIE を一つにするための鍵。
static std::string cieKey(const UnwindSection &u, const UnwindRecord &cie) {
  const Section &sec = *u.section;
  std::string key(reinterpret_cast<const char *>(sec.data.data() + cie.offset),
                  cie.size);
  for (uint32_t i = cie.relocFirst; i < cie.relocFirst + cie.relocCount; i++) {
    const Reloc &r = sec.relocs[i];
    uint64_t fields[4] = {r.offset - cie.offset, r.kind, uint64_t(r.addend),
                          uint64_t(uintptr_t(r.sym))};
    key.append(reinterpret_cast<const char *>(fields), sizeof fields);
  }
  return key;
}

void buildUnwind(Ctx &ctx) {
  auto *chunk = make<UnwindChunk>();
  std::map<std::string, uint64_t> cies;
  uint64_t off = 0;
  for (ObjectFile *f : ctx.objects) {
    for (Section *sec : f->sections) {
      if (!sec->unwind || sec->discarded)
        continue;
      UnwindSection *u = sec->unwind;
      for (uint32_t i = 0; i < u->records.size(); i++) {
        UnwindRecord &fde = u->records[i];
        if (fde.isCie || !fde.live)
          continue;
        UnwindRecord &cie = u->records[fde.cie];
        auto [it, inserted] = cies.try_emplace(cieKey(*u, cie), off);
        if (inserted) {
          cie.live = true;
          chunk->placed.push_back({u, fde.cie, off, 0});
          off += cie.size;
        }
        chunk->placed.push_back({u, i, off, it->second});
        off += fde.size;
        chunk->fdeCount++;
      }
    }
  }
  if (!chunk->fdeCount)
    return;
  chunk->size = off + 4;
  ctx.unwind = chunk;
  ctx.unwindIndex = make<UnwindIndexChunk>(*chunk);
}

void UnwindChunk::write(ChunkWriter &w, uint8_t *buf) const {
  for (const Placed &p : placed) {
    const UnwindRecord &rec = p.u->records[p.record];
    const Section &sec = *p.u->section;
    std::memcpy(buf + p.output, sec.data.data() + rec.offset, rec.size);
    if (!rec.isCie) {
      uint64_t field = p.output + rec.headerBytes;
      write32le(buf + field, uint32_t(field - p.cieOutput));
    }
    for (uint32_t i = rec.relocFirst; i < rec.relocFirst + rec.relocCount;
         i++) {
      const Reloc &r = sec.relocs[i];
      uint64_t at = p.output + (r.offset - rec.offset);
      applyRelocation(w, sec, r, buf + at, address + at);
    }
  }
  write32le(buf + size - 4, 0);
}

void UnwindIndexChunk::write(ChunkWriter &w, uint8_t *buf) const {
  std::vector<std::pair<uint64_t, uint64_t>> entries;
  for (const UnwindChunk::Placed &p : table.placed) {
    const UnwindRecord &rec = p.u->records[p.record];
    if (rec.isCie)
      continue;
    const Reloc &r = p.u->section->relocs[rec.pcBegin];
    entries.push_back(
        {targetAddress(*r.sym, r.addend), table.address + p.output});
  }
  llvm::stable_sort(entries,
                    [](auto &a, auto &b) { return a.first < b.first; });
  for (size_t i = 0; i < entries.size(); i++) {
    if (entries[i].first > UINT32_MAX || entries[i].second > UINT32_MAX) {
      error("アンワインドの索引のアドレスが 32 bit に収まらない");
      return;
    }
    write32le(buf + 8 * i, uint32_t(entries[i].first));
    write32le(buf + 8 * i + 4, uint32_t(entries[i].second));
  }
}

} // namespace lld::nos
