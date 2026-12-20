//===--- NocturneDependencies.h - Nocturne の依存の報告 ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 依存の報告 NDEP（Nocturne の docs/nocturne-clang-cli.md の 3 章）。コンパイラーの
// 本体（cc1）が翻訳単位の部分を書き、ドライバーが部分を集めて一つの報告にする。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_BASIC_NOCTURNEDEPENDENCIES_H
#define LLVM_CLANG_BASIC_NOCTURNEDEPENDENCIES_H

#include "clang/Basic/LLVM.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Error.h"
#include <map>
#include <string>
#include <vector>

namespace clang::nocturne {

/// NDEP の行の種類（3.2）。並びはファイルに書く順。
enum class DependencyKind { Out, In, Dep, Mod, Miss };

/// 種類ごとのパスの集まり。パスは正規化した完全パス（区切りはホストの物、"." と
/// ".." を除いた形）で持ち、ストアの名前の畳み込み（Nocturne の
/// common/store/names.c）で同じになるパスを一つにする。
class DependencyReport {
public:
  /// 完全パス \p Path を正規化して加える。正規化できないパスは write の誤りになる。
  void add(DependencyKind Kind, StringRef Path);

  /// NDEP の形のファイル \p Path の行を加える。
  llvm::Error addFile(StringRef Path);

  /// 種類ごとに重複を除き UTF-8 の byte の昇順に並べた NDEP を \p Path に書く。
  /// 失敗の時は何も書かない。
  llvm::Error write(StringRef Path) const;

private:
  /// 種類ごとに、畳み込んだパスから、書くパス（同じ畳み込みの綴りのうち byte の
  /// 昇順で最初の物）へ。
  std::map<DependencyKind, llvm::StringMap<std::string>> Paths;

  /// add が加えられなかったパスと、その理由。
  std::vector<std::string> Rejected;
};

} // namespace clang::nocturne

#endif // LLVM_CLANG_BASIC_NOCTURNEDEPENDENCIES_H
