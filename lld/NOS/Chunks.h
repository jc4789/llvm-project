//===- Chunks.h -----------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 出力に置く塊（Chunk）と、オブジェクトのセクション（Section）。Section は
// 入力のセクションで、そのまま出力の塊にもなる。リンカーが作る塊（スロット、
// サンク、ディスクリプター、まとめた MERGE、アンワインド）は Synthetic.h。
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_CHUNKS_H
#define LLD_NOS_CHUNKS_H

#include "Config.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/SmallVector.h"
#include <cstdint>
#include <vector>

namespace lld::nos {

class Chunk;
class MergedChunk;
struct UnwindSection;

// 出力の塊を書く時の状態：ベースリロケーションの場所（ベースからのアドレス）
// を集める。塊ごとに一つ持ち、別のスレッドで書いてよい。
struct ChunkWriter {
  const Ctx &ctx;
  std::vector<uint64_t> baseRelocations;
};

class Chunk {
public:
  enum class Kind : uint8_t {
    Section,
    Merged,
    Slots,
    Thunks,
    Descriptors,
    Unwind,
    UnwindIndex,
  };

  explicit Chunk(Kind k) : chunkKind(k) {}
  virtual ~Chunk() = default;

  // buf はこの塊の先頭（size byte）。中身を書き、リロケーションを当てる。
  virtual void write(ChunkWriter &w, uint8_t *buf) const = 0;

  Kind chunkKind;
  uint32_t alignShift = 0;
  uint64_t size = 0;
  // Layout が書く。マップするセクションと合成の塊はベースからのアドレス、
  // DEBUG は DWARF の部分の中の位置、BLOB は BLOB_DATA の中の位置。
  uint64_t address = 0;
};

// オブジェクトの一つのリロケーション。sym は解決の後のシンボル。
struct Reloc {
  uint64_t offset;
  int64_t addend;
  uint32_t kind;
  Symbol *sym;
};

// 入力のセクション。
class Section final : public Chunk {
public:
  Section() : Chunk(Kind::Section) {}
  void write(ChunkWriter &w, uint8_t *buf) const override;

  bool isMapped() const;
  bool isTls() const {
    return role == NOS_ROLE_TLS_DATA || role == NOS_ROLE_TLS_ZERO;
  }
  bool hasContent() const {
    return role != NOS_ROLE_ZERO && role != NOS_ROLE_TLS_ZERO;
  }
  // 診断に出す名前：「ファイル のセクション 名前」。
  std::string where(uint64_t offset) const;

  ObjectFile *file = nullptr;
  uint32_t index = 0;
  llvm::StringRef name;
  uint32_t role = 0;
  uint32_t flags = 0;
  uint32_t entryBytes = 0;
  uint32_t priority = 0;
  uint32_t dwarfPart = 0;
  uint32_t group = 0; // GROUPS の番号 + 1。0 はなし
  Section *parent = nullptr;
  llvm::SmallVector<Section *, 0> children;
  llvm::ArrayRef<uint8_t> data; // ZERO と TLS_ZERO は空
  std::vector<Reloc> relocs;    // offset の昇順

  // グループで負けたか、親が負けた。リンクに入らない。
  bool discarded = false;
  // 不要セクションの削除で残った（部分リンクでは discarded でない全部）。
  bool live = false;
  // CONSTANT で、イメージのアドレスの絶対値かインポートを持つ：RELOCATED
  // に置く。
  bool needsRelocated = false;
  // 名前付きの配列の一員。
  NamedArray *array = nullptr;
  // MERGE でまとめた（中身はその塊に置く）。
  MergedChunk *merged = nullptr;
  // UNWIND の CIE と FDE の記録。
  UnwindSection *unwind = nullptr;
  // このセクションを関数とする FDE（UnwindSection の記録の番号）。
  llvm::SmallVector<std::pair<UnwindSection *, uint32_t>, 0> fdes;
  // TLS のセクションの、TLS ブロックの中の位置（Layout が書く）。
  uint64_t tlsOffset = 0;
};

// 名前付きの配列（nos.h の「名前付きの配列」）。
struct NamedArray {
  llvm::StringRef name;
  std::vector<Section *> sections; // 読み込んだ順。参照だけの配列は空
  // Layout が書く：配列の範囲（ベースからのアドレス）。残ったセクションが
  // 無ければ、どちらも 0。
  uint64_t startAddress = 0;
  uint64_t endAddress = 0;
};

// 名前が C の識別子か（名前付きの配列になる名前）。
bool isCIdentifier(llvm::StringRef name);

} // namespace lld::nos

#endif
