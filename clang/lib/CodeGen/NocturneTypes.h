//===--- NocturneTypes.h - Nocturne の値の型の性質 ---------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 値の渡し方の規則（Nocturne の docs/nocturne-native-abi.md の §0）と呼び出しの
// 形の印（docs/nos.md の 3.5）が見る、型の性質。どちらもアーキテクチャーに
// 依らない。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_CODEGEN_NOCTURNETYPES_H
#define LLVM_CLANG_LIB_CODEGEN_NOCTURNETYPES_H

#include "clang/AST/Type.h"

namespace clang {
class ASTContext;

namespace CodeGen::nocturne {

/// 構造体、共用体、配列、複素数の中に、整数かポインターがあるか。大きさ 0 の
/// メンバーは数えない。整数のベクターは整数を含む。
bool containsInteger(const ASTContext &Context, QualType Ty);

/// データを一つも持たない型か：構造体と共用体で、メンバーと基底が全部データを
/// 持たない物（空の構造体と、その配列、名前の無いビットフィールド）。C++ の空の
/// クラスは大きさが 1 でも、Rust の大きさ 0 の型と同じに数える。
bool hasNoData(const ASTContext &Context, QualType Ty);

} // namespace CodeGen::nocturne
} // namespace clang

#endif // LLVM_CLANG_LIB_CODEGEN_NOCTURNETYPES_H
