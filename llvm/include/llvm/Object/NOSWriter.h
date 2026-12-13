//===- NOSWriter.h - Nocturne NOS files ------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// NOS のファイル（Nocturne の docs/nos.md）を書く部品：頭と表の一覧（3.1）、STRINGS、SHAPES、NAMES、表の中身。
// リンカー（イメージ、部分リンクのオブジェクト、.NDBG）と、中間表現のオブジェクト（5.7）を書くコンパイラーが使う。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_OBJECT_NOSWRITER_H
#define LLVM_OBJECT_NOSWRITER_H

#include "common/nos.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Compiler.h"
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace llvm {
namespace object {

/// 置く物の一つ。大きさと揃えを持ち、置いた後にファイルの中の位置を持つ。
struct NOSPiece {
  uint64_t bytes = 0;
  uint64_t align = 1;
  uint64_t position = 0;
};

/// 位置と大きさの組（STRINGS、SHAPES、NAMES の中）
struct NOSRange {
  uint64_t offset = 0;
  uint64_t bytes = 0;
};

/// STRINGS：同じ文字列は一つだけ置く。空の文字列は位置 0、大きさ 0（docs/nos.md の 9 章）。
class LLVM_ABI NOSStringsBuilder {
public:
  NOSRange add(StringRef S);
  const std::string &data() const { return Bytes; }

private:
  std::string Bytes;
  StringMap<uint64_t> Offsets;
};

/// SHAPES：8 byte の語の並び。同じ印は一つだけ置く。形の無い印は位置 0、大きさ 0。
class LLVM_ABI NOSShapesBuilder {
public:
  NOSRange add(StringRef Shape);
  const std::string &data() const { return Bytes; }

private:
  std::string Bytes;
  StringMap<uint64_t> Offsets;
};

/// NAMES：名前の並び。同じ並びは一つだけ置く。
class LLVM_ABI NOSNamesBuilder {
public:
  explicit NOSNamesBuilder(NOSStringsBuilder &Strings) : Strings(Strings) {}
  /// 並び Names を足し、NAMES の中の範囲（添字と数）を返す。
  NOSRange addRun(ArrayRef<StringRef> Names);
  /// 名前一つの添字（同じ名前は同じ添字）
  uint64_t addOne(StringRef Name);
  const std::vector<nos_name> &entries() const { return List; }

private:
  NOSStringsBuilder &Strings;
  std::vector<nos_name> List;
  std::map<std::vector<std::string>, uint64_t> Runs;
};

/// 書く表
struct NOSOutTable {
  uint64_t kind = 0;
  uint64_t architecture = NOS_NO_INDEX;
  /// 1 項の大きさ。項に分けない表は 0
  uint64_t entryBytes = 0;
  std::vector<uint8_t> content;
  NOSPiece piece;

  NOSOutTable(uint64_t Kind, uint64_t Architecture, uint64_t EntryBytes)
      : kind(Kind), architecture(Architecture), entryBytes(EntryBytes) {
    piece.align = 8;
  }
  template <typename T> void add(const T &Entry) {
    static_assert(sizeof(T) % 8 == 0, "表の項は 64 bit の欄でできている");
    const uint8_t *P = reinterpret_cast<const uint8_t *>(&Entry);
    content.insert(content.end(), P, P + sizeof(T));
  }
  void addBytes(ArrayRef<uint8_t> Bytes) {
    content.insert(content.end(), Bytes.begin(), Bytes.end());
  }
  void addBytes(StringRef Bytes) {
    addBytes(ArrayRef<uint8_t>(Bytes.bytes_begin(), Bytes.size()));
  }
};

/// 表の一覧の並び（(種類, アーキテクチャー) の昇順。NOS_NO_INDEX は同じ種類の最後）
LLVM_ABI bool nosTableBefore(const NOSOutTable *A, const NOSOutTable *B);

/// 頭と表の一覧の大きさ
LLVM_ABI uint64_t nosHeadBytes(uint64_t TableCount);

/// Out の先頭に頭と表の一覧を書く。Tables は nosTableBefore の順で、piece.position を持つ。
LLVM_ABI void writeNOSHead(uint8_t *Out, uint64_t Kind, NOSRange Name,
                           ArrayRef<const NOSOutTable *> Tables);

/// 領域を持たないファイル（オブジェクトと .NDBG）の表を置く：nosTableBefore の順に並べ、頭と表の一覧の後ろに 8 byte に
/// 揃えて続ける。中身の無い表は一覧から除く。表の後ろの位置を返す。
LLVM_ABI uint64_t placeNOSFlatTables(std::vector<NOSOutTable *> &Tables);

/// placeNOSFlatTables で置いた表と頭を、大きさ Bytes のファイルに書く。
LLVM_ABI std::vector<uint8_t> writeNOSFlatFile(uint64_t Kind, NOSRange Name,
                                               ArrayRef<NOSOutTable *> Tables,
                                               uint64_t Bytes);

/// アーキテクチャー Architecture の翻訳単位の中間表現 Modules を持つオブジェクト（docs/nos.md の 5.7）。中身は 8 byte に
/// 揃えて、表の後ろに置く。
LLVM_ABI std::vector<uint8_t>
writeNOSIRObject(StringRef Architecture, ArrayRef<ArrayRef<uint8_t>> Modules);

} // namespace object
} // namespace llvm

#endif
