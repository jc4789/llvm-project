//===- LTO.h ----------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// リンクの時の最適化（docs/nos.md の 5.7）。中間表現の翻訳単位を、アーキテクチャーごとにまとめて最適化してコードの
// オブジェクトにし、入力の中の翻訳単位の場所に置く。後のリンクは、コードのオブジェクトだけを見る。
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_LTO_H
#define LLD_NOS_LTO_H

namespace lld::nos {

/// ctx.irInputs をコードのオブジェクトにして ctx.objects に足す。
void compileIR();

} // namespace lld::nos

#endif
