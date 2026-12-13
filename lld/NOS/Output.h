//===- Output.h -------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// NOS のファイルを書く部品。頭と表の一覧、STRINGS、SHAPES、NAMES、表の中身は llvm/Object/NOSWriter.h が持ち、ここは
// リンカーの誤りと書き出しを足す。イメージ、部分リンクのオブジェクト、.NDBG が共に使う。
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_OUTPUT_H
#define LLD_NOS_OUTPUT_H

#include "common/nos.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Object/NOS.h"
#include "llvm/Object/NOSWriter.h"
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace lld::nos {

using Piece = llvm::object::NOSPiece;
using Span = llvm::object::NOSRange;
using StringsBuilder = llvm::object::NOSStringsBuilder;
using ShapesBuilder = llvm::object::NOSShapesBuilder;
using NamesBuilder = llvm::object::NOSNamesBuilder;
using OutTable = llvm::object::NOSOutTable;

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
