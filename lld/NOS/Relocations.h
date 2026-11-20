//===- Relocations.h ------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// x86-64 のリロケーション（nos.h の enum nos_x86_64_relocation）。走査で、
// 要るスロット、サンク、ディスクリプター、インポート、RELOCATED に移す
// CONSTANT のセクションを決め、書く時に値を当てる。
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_RELOCATIONS_H
#define LLD_NOS_RELOCATIONS_H

#include "Chunks.h"
#include <cstdint>

namespace lld::nos {

struct Declarations;

// リロケーションが指す先。
enum class Target : uint8_t {
  Image,    // イメージの中（ベースからのアドレス）
  Tls,      // TLS ブロックの中
  Absolute, // 値そのもの
  WeakZero, // WEAK の参照だけで定義が無い：0
  Import,   // ドライバーのインポート
  Unmapped, // マップしないセクション（UNWIND、DEBUG、DECLARATION、BLOB）
  Removed,  // 捨てたか削除したセクション
  Missing,  // 未定義
};

Target classify(const Ctx &ctx, const Symbol &s);
// Image のシンボルのアドレス。
uint64_t imageAddress(const Symbol &s);
// シンボルに addend を足した先。MERGE のセクションの SECTION のシンボルは、
// 値と addend の和で要素を選ぶ。
uint64_t targetAddress(const Symbol &s, int64_t addend);
// Tls のシンボルの、TLS ブロックの中の位置。
uint64_t tlsOffset(const Symbol &s);
// プログラムの Tls のシンボルの S - TP。プログラムの TLS ブロックは
// [TP - T, TP) にある（T は ctx.tlsSpan）。
int64_t threadPointerOffset(const Ctx &ctx, const Symbol &s);

// 残ったセクションのリロケーションを確かめ、合成の塊の中身を決める。
void scanRelocations(Ctx &ctx, const Declarations &decl);
// 一つのリロケーションを loc に当てる。p は loc のアドレス。
void applyRelocation(ChunkWriter &w, const Section &sec, const Reloc &r,
                     uint8_t *loc, uint64_t p);
// DEBUG のセクションのリロケーションを当てる。
void applyDebugRelocation(ChunkWriter &w, const Section &sec, const Reloc &r,
                          uint8_t *loc);

} // namespace lld::nos

#endif
