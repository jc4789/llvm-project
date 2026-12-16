//===- CheckIntWidth.h - 32 bit の計算が int の幅へ広がる所 -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_CHECK_INT_WIDTH_H
#define LLVM_CLANG_SEMA_CHECK_INT_WIDTH_H

namespace clang {
class Expr;
class RecordDecl;
class Sema;
namespace sema {

/// int が 32 bit より広い対象で、32 bit で巻き戻る計算のつもりの式が、巻き戻らずに
/// 上の bit を結果に出す所を警告する（-Wint-width）。E は完全な式で、型にも値にも
/// 依存しないこと。
void checkIntWidth(Sema &S, const Expr *E);

/// 幅を言わない int と 32 bit の数を重ねる union を警告する（-Wint-width-layout）。
void checkIntWidth(Sema &S, const RecordDecl *Union);

} // namespace sema
} // namespace clang

#endif // LLVM_CLANG_SEMA_CHECK_INT_WIDTH_H
