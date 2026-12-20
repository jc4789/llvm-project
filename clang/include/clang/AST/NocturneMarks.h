//===--- NocturneMarks.h - Nocturne の印の及ぶ範囲 --------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// エクスポートとインポートの印（Nocturne の docs/nos.md の 5.3）が、どの宣言に
// 及ぶか。クラスの印は、そのクラスのインラインでないメンバー関数と、インライン
// でない静的なデータのメンバーに及ぶ（docs/nocturne-cxx-abi.md の 4 章）。
// インラインの定義は、どのイメージでもその場で組む写しである。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_NOCTURNEMARKS_H
#define LLVM_CLANG_AST_NOCTURNEMARKS_H

#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"

namespace clang {

/// D の印 AttrT。宣言（再宣言を含む最新宣言）自身の印か、クラスのメンバー
/// （ネストしたクラスのメンバーを含む）なら、最も内側の印を持つ外側のクラスの印。
template <typename AttrT> const AttrT *getNocturneMark(const NamedDecl &D) {
  const auto *MostRecent = cast<NamedDecl>(D.getMostRecentDecl());
  if (const auto *A = MostRecent->getAttr<AttrT>())
    return A;
  if (const auto *A = D.getAttr<AttrT>())
    return A;
  if (isa<CXXRecordDecl>(D))
    return nullptr;
  if (const auto *FD = dyn_cast<FunctionDecl>(MostRecent); FD && FD->isInlined())
    return nullptr;
  if (const auto *VD = dyn_cast<VarDecl>(MostRecent); VD && VD->isInline())
    return nullptr;
  for (const DeclContext *DC = D.getDeclContext();
       const auto *Class = dyn_cast_or_null<CXXRecordDecl>(DC);
       DC = Class->getDeclContext()) {
    const auto *RecentClass = cast<CXXRecordDecl>(Class->getMostRecentDecl());
    if (RecentClass->hasAttr<NocturneExportAttr>() ||
        RecentClass->hasAttr<NocturneImportAttr>())
      return RecentClass->getAttr<AttrT>();
  }
  return nullptr;
}

} // namespace clang

#endif // LLVM_CLANG_AST_NOCTURNEMARKS_H
