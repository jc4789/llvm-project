//===--- ImplementationNames.h - 実装だけが書く名前 ---------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Nocturne の C と C++ で、実装（コンパイラーのリソースの見出し、C++ の標準
// ライブラリーの見出し、実装に属すると宣言した翻訳単位）だけが書く名前と、
// プログラムが代わりに書く物。表は ImplementationNames.def にある。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_BASIC_IMPLEMENTATIONNAMES_H
#define LLVM_CLANG_BASIC_IMPLEMENTATIONNAMES_H

#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/StringRef.h"
#include <optional>

namespace clang::nocturne {

/// 予約の形の名前か（__ か、_ と大文字で始まる。C23 の 7.1.3）。
bool isReservedSpelling(llvm::StringRef Name);

/// 規格がプログラムに与えた、予約の形の鍵語か。
bool isStandardReservedName(llvm::StringRef Name);

/// 字句の段でなく、構文の段が断る名前か（GNU の属性の構文）。
bool isParsedImplementationName(llvm::StringRef Name);

/// プログラムが実装の名前の代わりに書く物。
struct ProgramSpelling {
  std::string Write;         ///< C の書き方（空は書き方が無い）
  llvm::StringRef Header;    ///< C の書き方を宣言する見出し（空は言語の語）
  std::string WriteCXX;      ///< C++ の書き方（空は書き方が無い）
  llvm::StringRef HeaderCXX; ///< C++ の書き方を宣言する見出し
  bool Same = false;         ///< 同じ引数を同じ順に受ける
};

/// 表の書き方。表に無ければ std::nullopt（書き方が無い）。
std::optional<ProgramSpelling> programSpelling(llvm::StringRef Name);

/// 表に名前で書いた、実装だけが書く名前を全部渡す。
void forEachTableName(llvm::function_ref<void(llvm::StringRef)> Fn);

/// GNU の属性の構文の属性で、Nocturne の書き方が別の属性の物。
struct AttributeSpelling {
  llvm::StringRef Write; ///< [[ ]] の中に書く名前（空は書き方が無い）
  bool QuoteFirst = false;
  llvm::StringRef Form; ///< 引数の意味が違う時の、文で言う書き方
};
std::optional<AttributeSpelling> gnuAttributeSpelling(llvm::StringRef Name);

/// ほかのコンパイラー、OS、C の標準ライブラリーを名乗る名前か。
bool isOtherPlatformName(llvm::StringRef Name);

} // namespace clang::nocturne

#endif
