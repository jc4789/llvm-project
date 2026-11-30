//===- Unwind.h -----------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 巻き戻しの表（docs/nocturne-native-abi.md の §0、nos.h の struct
// nos_unwind）。オブジェクトの UNWIND のセクションは記録の並びで、関数の
// セクションを親とする子なので、関数が残る時だけ残る。リンカーは残った記録を
// CONSTANT の一つの並びに集め、start の昇順に並べる。言語の表と 8 byte の欄は
// 普通の CONSTANT のセクション（関数の子）で、ここでは扱わない。
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_UNWIND_H
#define LLD_NOS_UNWIND_H

#include "Chunks.h"
#include <vector>

namespace lld::nos {

// オブジェクトの UNWIND のセクションの形を確かめる：大きさが記録の倍数、
// 親がある、リロケーションは記録の start と language の欄の IMAGE64 だけで、
// どの記録も start にリロケーションを持つ。
bool checkUnwind(const Section &sec);

// 残った記録の並び。CONSTANT に置く。
class UnwindChunk final : public Chunk {
public:
  UnwindChunk() : Chunk(Kind::Unwind) { alignShift = 3; }
  void write(ChunkWriter &w, uint8_t *buf) const override;

  std::vector<Section *> sections; // 残った UNWIND のセクション
};

// 残った記録の並びを作る（プログラムとライブラリー）。start が親のセクション
// を指さない記録はエラー。
void buildUnwind(Ctx &ctx);

} // namespace lld::nos

#endif
