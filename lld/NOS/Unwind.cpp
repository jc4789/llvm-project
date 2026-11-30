//===- Unwind.cpp ---------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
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
#include <cstring>

using namespace llvm;
using namespace llvm::support::endian;

namespace lld::nos {

static constexpr uint64_t recordBytes = sizeof(nos_unwind);
static constexpr uint64_t startField = offsetof(nos_unwind, start);
static constexpr uint64_t languageField = offsetof(nos_unwind, language);

bool checkUnwind(const Section &sec) {
  auto fail = [&](uint64_t at, const Twine &why) {
    error(sec.where(at) + "：巻き戻しの記録：" + why);
    return false;
  };
  if (sec.size % recordBytes)
    return fail(0, "大きさが記録（" + Twine(recordBytes) + " byte）の倍数でない");
  if (!sec.parent)
    return fail(0, "親（記録の範囲を持つ関数のセクション）が無い");
  size_t next = 0; // 次に start のリロケーションが要る記録
  for (const Reloc &r : sec.relocs) {
    uint64_t field = r.offset % recordBytes;
    if (r.kind != NOS_X86_64_IMAGE64 ||
        (field != startField && field != languageField))
      return fail(r.offset, "リロケーションは start と language の欄の "
                            "IMAGE64 だけ");
    if (field == startField) {
      if (r.offset / recordBytes != next)
        return fail(next * recordBytes, "start にリロケーションが無い");
      next++;
    }
  }
  if (next != sec.size / recordBytes)
    return fail(next * recordBytes, "start にリロケーションが無い");
  return true;
}

void buildUnwind(Ctx &ctx) {
  auto *chunk = make<UnwindChunk>();
  for (ObjectFile *f : ctx.objects) {
    for (Section *sec : f->sections) {
      if (sec->role != NOS_ROLE_UNWIND || !sec->live || !sec->size)
        continue;
      for (const Reloc &r : sec->relocs) {
        if (r.offset % recordBytes != startField)
          continue;
        const Symbol &s = *r.sym;
        if (s.kind != Symbol::Kind::Defined || s.section != sec->parent) {
          error(sec->where(r.offset) + "：巻き戻しの記録の start が親の"
                                       "セクションを指さない（" +
                s.describe() + "）");
          continue;
        }
        // 範囲 [start, start + length) が親の中にある。
        uint64_t length = read64le(sec->data.data() + r.offset - startField +
                                   offsetof(nos_unwind, length));
        uint64_t start = s.value + r.addend;
        if (start > sec->parent->size || length > sec->parent->size - start)
          error(sec->where(r.offset) + "：巻き戻しの記録の範囲が親のセクション"
                                       "（" +
                Twine(sec->parent->size) + " byte）の外");
      }
      chunk->sections.push_back(sec);
      chunk->size += sec->size;
    }
  }
  if (chunk->size)
    ctx.unwind = chunk;
}

// 記録を写してリロケーションを当て、start の昇順に並べる。
void UnwindChunk::write(ChunkWriter &w, uint8_t *buf) const {
  uint64_t at = 0;
  for (const Section *sec : sections) {
    std::memcpy(buf + at, sec->data.data(), sec->size);
    for (const Reloc &r : sec->relocs)
      applyRelocation(w, *sec, r, buf + at + r.offset, address + at + r.offset);
    at += sec->size;
  }
  size_t count = size / recordBytes;
  std::vector<nos_unwind> records(count);
  std::memcpy(records.data(), buf, size);
  llvm::stable_sort(records, [](const nos_unwind &a, const nos_unwind &b) {
    return a.start < b.start;
  });
  for (size_t i = 0; i + 1 < count; i++)
    if (uint64_t(records[i].start) + records[i].length > records[i + 1].start)
      error("巻き戻しの記録の範囲が重なる：0x" +
            Twine::utohexstr(records[i].start) + " から " +
            Twine(records[i].length) + " byte と、0x" +
            Twine::utohexstr(records[i + 1].start) + " から");
  std::memcpy(buf, records.data(), size);
}

} // namespace lld::nos
