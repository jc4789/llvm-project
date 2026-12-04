//===- Symbols.h ------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 名前の解決（docs/nos.md の 5.2、5.3、3.4、3.5、3.12）。アーキテクチャーごとの入力（Partition）は、別々のイメージを
// 組むのと同じに名前を解き、Image が一つのファイルにまとめる。
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_SYMBOLS_H
#define LLD_NOS_SYMBOLS_H

#include "InputFiles.h"
#include "llvm/ADT/StringMap.h"
#include <map>
#include <memory>
#include <vector>

namespace lld::nos {

/// インポートの相手：ライブラリーの名前、名前と形、OPTIONAL。全部のアーキテクチャーで一つで、コードが読む語も一つ
struct Import {
  std::string id;
  llvm::StringRef library;
  llvm::object::NOSKey key;
  bool optional = false;
  /// 入力の中の相手のイメージ（checkImport が引く）
  LibraryInput *lib = nullptr;
  bool checked = false;
  bool valid = false;
  /// WORD_RELATIVE32 で読む語（使う時に作る）
  Piece *word = nullptr;

  std::string describe() const;
};

/// IMAGE の名前の定義
struct Definition {
  llvm::object::NOSKey key;
  Chunk *chunk = nullptr;
  uint64_t offset = 0;
  uint64_t flags = 0;
  ObjectInput *file = nullptr;
  uint64_t symbol = 0;
};

/// 関数の任意の道の一つ（docs/nos.md の 3.12）
struct Choice {
  Target entry;
  std::vector<llvm::StringRef> features;
  llvm::StringRef cpu;
};

/// 道を持つ関数。chunk と offset は基の名前の定義（下限の道）
struct PathFunction {
  Chunk *chunk = nullptr;
  uint64_t offset = 0;
  /// 照らす順。最後の項は下限の道で、条件を持たない
  std::vector<Choice> choices;
  /// コードとエクスポートが読む語（使う時に作る）
  Piece *word = nullptr;
};

struct ExportEntry {
  llvm::object::NOSKey key;
  uint64_t flags = 0; // NOS_EXPORT_GATE
  const Definition *definition = nullptr;
};

struct ForwardEntry {
  llvm::object::NOSKey key;
  llvm::StringRef library;
};

/// 一つのアーキテクチャーの入力
struct Partition {
  llvm::StringRef architecture;
  const Arch *arch = nullptr;
  /// 出力の ARCHITECTURES の添字
  uint64_t index = 0;
  std::vector<ObjectInput *> objects;
  /// 全部のオブジェクトが BRANCH_TARGETS を持つ
  bool branchTargets = true;

  /// 名前ごとの IMAGE の定義
  llvm::StringMap<std::vector<std::unique_ptr<Definition>>> definitions;
  /// (name, shape) の byte の昇順
  std::vector<ExportEntry> exports;
  std::vector<ForwardEntry> forwards;
  /// 道を持つ関数。鍵は基の定義の塊と位置
  std::map<std::pair<const Chunk *, uint64_t>, PathFunction> paths;
  /// --entry の名前
  Target entry;
  /// 生きている翻訳単位（ctx.units の添字）
  std::vector<bool> unitLive;

  /// 塊 c の位置 offset に基を持つ道の関数。無ければ nullptr
  PathFunction *pathAt(const Chunk *c, uint64_t offset);
};

/// 全部のオブジェクトをアーキテクチャーごとの Partition に分ける。
void makePartitions();

/// p の名前を解く：定義、参照、インポート、エクスポート、転送、道、入口。
void resolveSymbols(Partition &p);

/// 全部の Partition のエクスポートと転送が同じ並びか（docs/nos.md の 2 章）。
void checkSameInterface();

/// 書き換えの項 r の相手。THREAD_INDEX_RELATIVE32 は相手を持たない。
const Target &targetOf(const Chunk &c, const nos_relocation &r);

/// インポートの相手が入力のライブラリーにあり、名前と形がエクスポートか転送に結ぶかを、一度だけ確かめる。
bool checkImport(Import &import);

} // namespace lld::nos

#endif
