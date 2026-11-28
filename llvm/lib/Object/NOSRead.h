//===- NOSRead.h - Shared checks of the .NOS reader -------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// NOS.cpp、NOSObjectFile.cpp、NOSImageFile.cpp が共有する範囲の検査と、拡張の規則
// （docs/nos.md の 3 章）に従うエントリーとテーブルの一覧の読み込み。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_OBJECT_NOSREAD_H
#define LLVM_LIB_OBJECT_NOSREAD_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Object/Error.h"
#include "llvm/Object/NOS.h"
#include "llvm/Support/Error.h"
#include <algorithm>
#include <cstring>

namespace llvm {
namespace object {
namespace nos {

/// [Offset, Offset + Bytes) が [0, Limit) に収まるか。
inline bool within(uint64_t Offset, uint64_t Bytes, uint64_t Limit) {
  return Bytes <= Limit && Offset <= Limit - Bytes;
}

/// Count 個の Stride byte の配列 [Offset, …) が [0, Limit) に収まり、Align に揃うか。
inline bool arrayWithin(uint64_t Offset, uint64_t Count, uint64_t Stride,
                        uint64_t Align, uint64_t Limit) {
  if (Offset % Align || (Count && Stride > UINT64_MAX / Count))
    return false;
  return within(Offset, Count * Stride, Limit);
}

/// 大きさ Stride の要素から、知る分を読む。Stride が型より小さければ、足りない後ろを
/// 0 にする（拡張の規則）。範囲は呼ぶ側が確かめ済み。
template <class T>
T readKnown(ArrayRef<uint8_t> Bytes, uint64_t Offset, uint64_t Stride) {
  T Out;
  std::memset(&Out, 0, sizeof Out);
  std::memcpy(&Out, Bytes.data() + Offset,
              std::min<uint64_t>(Stride, sizeof Out));
  return Out;
}

/// テーブルの種類ごとの決まり。
struct TableRule {
  uint32_t MinBytes; ///< エントリーの最初の大きさ。0 はエントリーに分けない byte 列
  bool Critical;     ///< CRITICAL であるべきか
  bool Detached;     ///< DETACHED であるべきか
  bool One;          ///< エントリーは一つだけ
  bool Unused = false; ///< 空きの番号：知らない種類と同じに扱う
};

/// Base の中の List から、Count 個の Stride byte のテーブルの記述を読む。中身は
/// [0, Base.size()) の中。Rules の添字が種類（1 から）で、Out も同じ添字。Dwarf が
/// 空でなければ、NOS_IMAGE_DWARF + 部分のテーブルを部分の添字で受ける。知らない種類の
/// CRITICAL のテーブルはエラー、CRITICAL でなければ読み飛ばす。
Error readTableList(ArrayRef<uint8_t> Base, uint64_t List, uint32_t Count,
                    uint32_t Stride, ArrayRef<TableRule> Rules,
                    MutableArrayRef<NOSTable> Out,
                    MutableArrayRef<NOSTable> Dwarf);

/// スライスのヘッダー（どれも先頭が head_bytes）の、知る分。
template <class T>
Expected<T> readSliceHead(ArrayRef<uint8_t> Slice, uint64_t Head,
                          uint32_t Min) {
  if (!within(Head, Min, Slice.size()))
    return createError("スライスのヘッダーがスライスの外");
  uint32_t HeadBytes = readKnown<uint32_t>(Slice, Head, 4);
  if (HeadBytes < Min || !within(Head, HeadBytes, Slice.size()))
    return createError("スライスのヘッダーの大きさ");
  return readKnown<T>(Slice, Head, HeadBytes);
}

/// テーブルの一覧の記述（数、大きさ、位置）が、スライスの中にあるか。
inline Error checkTableArray(uint32_t Count, uint32_t Stride, uint64_t List,
                             uint64_t Limit) {
  if (Count && (Stride < NOS_MIN_TABLE || Stride % 8 ||
                !arrayWithin(List, Count, Stride, 8, Limit)))
    return createError("テーブルの一覧");
  return Error::success();
}

/// 機能の配列：uint16_t の昇順で重複しない。
Error checkFeatures(ArrayRef<uint8_t> Slice, uint64_t At, uint32_t Count);

/// Table（byte 列）の Offset から、テーブルの中に NUL があるか。
inline bool isString(StringRef Table, uint64_t Offset) {
  return Offset < Table.size() &&
         Table.find('\0', Offset) != StringRef::npos;
}

/// isString で確かめた名前。
inline StringRef stringAt(StringRef Table, uint64_t Offset) {
  return StringRef(Table.data() + Offset);
}

/// スライスの中の、テーブルの中身。
inline StringRef tableBytes(ArrayRef<uint8_t> Slice, const NOSTable &T) {
  return T.Present ? toStringRef(Slice.slice(T.Offset, T.Bytes)) : StringRef();
}

} // namespace nos
} // namespace object
} // namespace llvm

#endif // LLVM_LIB_OBJECT_NOSREAD_H
