//===- Unwind.h -----------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// アンワインドの表（docs/nocturne-native-abi.md §0：DWARF の CFI、.eh_frame の
// 形の CIE と FDE）。UNWIND のセクションを記録に分け、残った関数の FDE と、
// それが使う CIE だけを並べ、関数の先頭の昇順の索引（struct nos_unwind）を
// 作る。FDE は関数を残さない：関数が残った時だけ FDE が残る。
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_UNWIND_H
#define LLD_NOS_UNWIND_H

#include "Chunks.h"
#include <vector>

namespace lld::nos {

struct UnwindRecord {
  uint64_t offset;      // セクションの中の記録の先頭
  uint64_t size;        // 長さの欄を含む記録の全体
  uint32_t headerBytes; // 長さの欄（4 か、64 bit の長さなら 12）
  bool isCie;
  uint32_t cie;        // FDE：その CIE の記録の番号
  uint32_t pcBegin;    // FDE：pc_begin のリロケーションの番号
  uint32_t relocFirst; // この記録の中のリロケーション（Section::relocs）
  uint32_t relocCount;
  bool live = false; // FDE：関数が残った。CIE：残った FDE が使う
};

struct UnwindSection {
  Section *section;
  std::vector<UnwindRecord> records;
};

// UNWIND のセクションを記録に分ける。壊れていればエラーを出して null。
UnwindSection *parseUnwind(Section &sec);

// 残った FDE と、それが使う CIE（同じ中身の CIE は一つ）を並べた表。
// CONSTANT に置く。終わりに長さ 0 の記録を置く。
class UnwindChunk final : public Chunk {
public:
  UnwindChunk() : Chunk(Kind::Unwind) { alignShift = 3; }
  void write(ChunkWriter &w, uint8_t *buf) const override;

  struct Placed {
    const UnwindSection *u;
    uint32_t record;
    uint64_t output;    // 塊の中の位置
    uint64_t cieOutput; // FDE：その CIE の塊の中の位置
  };
  std::vector<Placed> placed;
  uint32_t fdeCount = 0;
};

// 関数の先頭の昇順の索引。CONSTANT に置く。
class UnwindIndexChunk final : public Chunk {
public:
  explicit UnwindIndexChunk(const UnwindChunk &table)
      : Chunk(Kind::UnwindIndex), table(table) {
    alignShift = 3;
    size = uint64_t(table.fdeCount) * sizeof(nos_unwind);
  }
  void write(ChunkWriter &w, uint8_t *buf) const override;

  const UnwindChunk &table;
};

// 不要セクションの削除の前に、FDE をその関数のセクションに結ぶ。
void attachFdes(Ctx &ctx);
// 残った FDE の表と索引を作る（プログラムとライブラリー）。
void buildUnwind(Ctx &ctx);

} // namespace lld::nos

#endif
