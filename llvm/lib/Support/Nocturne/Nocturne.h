//===- llvm/Support/Nocturne/Nocturne.h - Common Nocturne Include File ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Support の Nocturne の実装は、中核の契約 nocturne.core（<nocturne/core.h>）の上にある：種類ごとのハンドル、
// 完全なパスで名指す文書とフォルダー、メッセージのチャネル、アプリ。文の引数はアドレスと byte の数で渡し、
// 文の結果（out text）は NUL で終わらない。この見出しは、幾つもの実装が使うものを持つ。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_SUPPORT_NOCTURNE_NOCTURNE_H
#define LLVM_LIB_SUPPORT_NOCTURNE_NOCTURNE_H

#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/Twine.h"
#include "llvm/Support/FileSystem.h"
#include <cstdint>
#include <nocturne/core.h>
#include <string>
#include <system_error>

namespace llvm {
namespace sys {
namespace nocturne {

/// 失敗した n_result は契約の結果コード（N_ERR_*）の負の値で、ISO C の errno の値はその数なので、generic の
/// 分類が名指し、std::errc と比べられる。
inline std::error_code errorCode(n_result R) {
  return std::error_code(static_cast<int>(-R), std::generic_category());
}

/// ErrMsg があれば、Prefix と EC の文を書く。
inline void setErrMsg(std::string *ErrMsg, const Twine &Prefix,
                      std::error_code EC) {
  if (ErrMsg)
    *ErrMsg = (Prefix + ": " + EC.message()).str();
}

/// 文を書く関数（out text：容量まで書き、全部の byte の数を返す）の結果の全部。Get(char *, size_t) は
/// n_result を返す。失敗なら空で、R に結果を書く。
template <typename GetText>
std::string outText(GetText Get, n_result *R = nullptr) {
  std::string Text(256, '\0');
  for (;;) {
    n_result Length = Get(Text.data(), Text.size());
    if (R)
      *R = Length < 0 ? Length : 0;
    if (Length < 0)
      return std::string();
    if (static_cast<size_t>(Length) <= Text.size()) {
      Text.resize(Length);
      return Text;
    }
    Text.resize(Length);
  }
}

/// 結果コードの文。
inline std::string resultText(n_result R) {
  return outText([R](char *Text, size_t Capacity) {
    return n_result_text(R, Text, Capacity);
  });
}

/// Nocturne が受け取る形のパス：完全なパス（"C:\a\b"。"." と ".." を解く）で、完全でなければこのアプリの今の
/// フォルダーの中で取る。Result は NUL を持たない。
std::error_code completePath(const Twine &Path, SmallVectorImpl<char> &Result);

/// Name が名指すプログラムの完全なパス（n_find_program）。無ければ空。
std::string findProgram(StringRef Name);

/// fs のハンドル（fs::file_t）を、契約の種類ごとのハンドルとして渡す。
inline n_handle handle(fs::file_t H) { return n_handle{H}; }
inline n_document document(fs::file_t H) { return n_document{H}; }
inline n_channel channel(fs::file_t H) { return n_channel{H}; }

/// 文書には共有のカーソルが無いので、fs がハンドルごとに次に読み書きする所を持つ：fs が開いた文書は頭から、
/// 足すために開いた文書は終わりに。アプリが渡された文書（入力か出力）は頭から読み、終わりに書く（その出力を
/// 後で別のアプリが読む）。チャネルはバイトを順に、メッセージとして運ぶ。
///
/// 読みは fs::readNativeFile。write は Data の全部を H の書く所に書く。
std::error_code write(fs::file_t H, StringRef Data);

/// H が文書で次に読み書きする所。足す形の文書とチャネルは -1。
int64_t position(fs::file_t H);
std::error_code setPosition(fs::file_t H, uint64_t Position);

/// H を閉じ（置き換える形の文書は保存する）、fs が H について持つものを忘れる。
std::error_code close(fs::file_t H);

} // namespace nocturne
} // namespace sys
} // namespace llvm

#endif
