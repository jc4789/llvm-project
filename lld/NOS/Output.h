//===- Output.h -------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS のファイルを書く部品：頭と表の一覧（docs/nos.md の 3.1）、STRINGS、SHAPES、NAMES、表の中身。イメージ、部分リンクの
// オブジェクト、.NDBG が共に使う。
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_OUTPUT_H
#define LLD_NOS_OUTPUT_H

#include "common/nos.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Object/NOS.h"
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace lld::nos {

/// 置く物の一つ。大きさと揃えを持ち、置いた後にファイルの中の位置を持つ。
struct Piece {
  uint64_t bytes = 0;
  uint64_t align = 1;
  uint64_t position = 0;
};

/// 位置と大きさの組（STRINGS、SHAPES、NAMES の中）
struct Span {
  uint64_t offset = 0;
  uint64_t bytes = 0;
};

/// STRINGS：同じ文字列は一つだけ置く。空の文字列は位置 0、大きさ 0（docs/nos.md の 9 章）。
class StringsBuilder {
public:
  Span add(llvm::StringRef s);
  const std::string &data() const { return bytes; }

private:
  std::string bytes;
  llvm::StringMap<uint64_t> offsets;
};

/// SHAPES：8 byte の語の並び。同じ印は一つだけ置く。形の無い印は位置 0、大きさ 0。
class ShapesBuilder {
public:
  Span add(llvm::StringRef shape);
  const std::string &data() const { return bytes; }

private:
  std::string bytes;
  llvm::StringMap<uint64_t> offsets;
};

/// NAMES：名前の並び。同じ並びは一つだけ置く。
class NamesBuilder {
public:
  explicit NamesBuilder(StringsBuilder &strings) : strings(strings) {}
  /// 並び names を足し、NAMES の中の範囲（添字と数）を返す。
  Span addRun(llvm::ArrayRef<llvm::StringRef> names);
  /// 名前一つの添字（同じ名前は同じ添字）
  uint64_t addOne(llvm::StringRef name);
  const std::vector<nos_name> &entries() const { return list; }

private:
  StringsBuilder &strings;
  std::vector<nos_name> list;
  std::map<std::vector<std::string>, uint64_t> runs;
};

/// 書く表
struct OutTable {
  uint64_t kind = 0;
  uint64_t architecture = NOS_NO_INDEX;
  /// 1 項の大きさ。項に分けない表は 0
  uint64_t entryBytes = 0;
  std::vector<uint8_t> content;
  Piece piece;

  OutTable(uint64_t kind, uint64_t architecture, uint64_t entryBytes)
      : kind(kind), architecture(architecture), entryBytes(entryBytes) {
    piece.align = 8;
  }
  template <typename T> void add(const T &entry) {
    static_assert(sizeof(T) % 8 == 0, "表の項は 64 bit の欄でできている");
    const uint8_t *p = reinterpret_cast<const uint8_t *>(&entry);
    content.insert(content.end(), p, p + sizeof(T));
  }
  void addBytes(llvm::ArrayRef<uint8_t> bytes) {
    content.insert(content.end(), bytes.begin(), bytes.end());
  }
  void addBytes(llvm::StringRef bytes) {
    addBytes(llvm::ArrayRef<uint8_t>(bytes.bytes_begin(), bytes.size()));
  }
};

/// 表の一覧の並び（(種類, アーキテクチャー) の昇順。NOS_NO_INDEX は同じ種類の最後）
bool tableBefore(const OutTable *a, const OutTable *b);

/// 頭と表の一覧の大きさ
uint64_t headBytes(uint64_t tableCount);

/// out の先頭に頭と表の一覧を書く。tables は tableBefore の順で、piece.position を持つ。
void writeHead(uint8_t *out, uint64_t kind, Span name,
               llvm::ArrayRef<const OutTable *> tables);

/// 領域を持たないファイル（オブジェクトと .NDBG）の表を置く：tableBefore の順に並べ、頭と表の一覧の後ろに 8 byte に揃えて
/// 続ける。中身の無い表は一覧から除く。表の後ろの位置を返す。
uint64_t placeFlatTables(std::vector<OutTable *> &tables);

/// placeFlatTables で置いた表と頭を、大きさ bytes のファイルに書く。
std::vector<uint8_t> writeFlatFile(uint64_t kind, Span name,
                                   llvm::ArrayRef<OutTable *> tables,
                                   uint64_t bytes);

/// buf（8 byte に揃った記憶）が docs/nos.md の 9 章の規則を通るかを確かめる。通らなければ誤りにする（リンカーの誤り）。
bool verifyOutput(llvm::ArrayRef<uint8_t> buf, llvm::StringRef what);

/// buf をファイル path に書く
void writeFile(llvm::StringRef path, llvm::ArrayRef<uint8_t> buf);

inline uint64_t alignUp(uint64_t x, uint64_t align) {
  return (x + align - 1) & ~(align - 1);
}

inline void write64(uint8_t *p, uint64_t v) { std::memcpy(p, &v, 8); }
inline void write32(uint8_t *p, uint32_t v) { std::memcpy(p, &v, 4); }
inline uint64_t read64(const uint8_t *p) {
  uint64_t v;
  std::memcpy(&v, p, 8);
  return v;
}

} // namespace lld::nos

#endif
