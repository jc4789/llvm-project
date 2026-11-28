//===- Synthetic.h --------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// リンカーが作る塊：スロット（G）、インポートのサンク、TLS のディスクリプター
// （D）、まとめた MERGE のセクション。
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_SYNTHETIC_H
#define LLD_NOS_SYNTHETIC_H

#include "Chunks.h"
#include "llvm/ADT/CachedHashString.h"
#include "llvm/ADT/DenseMap.h"
#include <vector>

namespace lld::nos {

// 8 byte のスロットの並び。中身はシンボルのアドレス（イメージの中ならベース
// リロケーションを持つ）。インポートのスロットは 0 で、マップする側が書く
// （ベースリロケーションを持たない）。TLS のシンボルのスロット（プログラムの TP_SLOT32）の中身は
// S - TP。RELOCATED に置く。
class SlotsChunk final : public Chunk {
public:
  SlotsChunk() : Chunk(Kind::Slots) { alignShift = 3; }
  uint32_t add(Symbol *s);
  uint64_t slotAddress(const Symbol &s) const;
  void write(ChunkWriter &w, uint8_t *buf) const override;

  std::vector<Symbol *> symbols;
};

// インポートを call か jmp で呼び、データの中の相対の参照（相対の vtable の
// 項）で指すためのサンク：
// jmp [rip + スロット]（ff 25 disp32）と int3 二つ。CODE に置く。
class ThunksChunk final : public Chunk {
public:
  static constexpr uint64_t thunkBytes = 8;
  explicit ThunksChunk(const SlotsChunk &slots)
      : Chunk(Kind::Thunks), slots(slots) {
    alignShift = 4;
  }
  uint32_t add(Symbol *s);
  uint64_t thunkAddress(const Symbol &s) const;
  void write(ChunkWriter &w, uint8_t *buf) const override;

  const SlotsChunk &slots;
  std::vector<Symbol *> symbols;
};

// ライブラリーの TLS のディスクリプター：16 byte の {解決の関数のアドレス、
// 引数}（docs/nos.md の 5.5）。1 語目は中核のライブラリーの解決の関数の
// インポート（中核のライブラリー自身なら、ベースリロケーションを持つ定義の
// アドレス）。2 語目は TLS_ARGUMENTS の項で、マップする側がイメージの TLS の
// 配置から書く。ファイルの中はどちらも 0。RELOCATED に置く。
class DescriptorsChunk final : public Chunk {
public:
  explicit DescriptorsChunk(const Symbol &resolver)
      : Chunk(Kind::Descriptors), resolver(resolver) {
    alignShift = 4;
  }
  uint32_t add(Symbol *s);
  uint64_t descriptorAddress(const Symbol &s) const;
  void write(ChunkWriter &w, uint8_t *buf) const override;

  const Symbol &resolver;
  std::vector<Symbol *> symbols;
};

// MERGE のセクションをまとめた塊。同じ要素は一つにする。CONSTANT に置く。
class MergedChunk final : public Chunk {
public:
  MergedChunk(bool strings, uint32_t entryBytes, uint32_t alignShift)
      : Chunk(Kind::Merged), strings(strings), entryBytes(entryBytes) {
    this->alignShift = alignShift;
  }
  // sec の要素を足す。sec->merged をこの塊にする。
  void add(Section *sec);
  // sec の offset の、まとめた後のアドレス。
  uint64_t outputAddress(const Section *sec, uint64_t offset) const;
  void write(ChunkWriter &w, uint8_t *buf) const override;

  const bool strings;
  const uint32_t entryBytes;

private:
  struct Piece {
    uint64_t input;  // セクションの中の位置
    uint64_t output; // 塊の中の位置
  };
  std::vector<llvm::StringRef> contents; // 塊の中の要素（出力の順）
  std::vector<uint64_t> offsets;         // contents の塊の中の位置
  llvm::DenseMap<llvm::CachedHashStringRef, uint64_t> unique;
  llvm::DenseMap<const Section *, std::vector<Piece>> pieces;
};

// live な MERGE のセクションをまとめる（リロケーションを持つものは
// まとめない）。
void mergeSections(Ctx &ctx);

} // namespace lld::nos

#endif
