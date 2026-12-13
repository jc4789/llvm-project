//===- InputFiles.h ---------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 入力：オブジェクト（.NOBJ）と、インポートの相手のイメージ（.NLIB、ドライバーは .NKRN）。どちらも docs/nos.md の
// 9 章の読み手で確かめてから使う。
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_INPUT_FILES_H
#define LLD_NOS_INPUT_FILES_H

#include "Config.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Object/NOS.h"
#include <string>
#include <vector>

namespace llvm::object {
struct NOSPiece;
}

namespace lld::nos {

struct Arch;
struct Chunk;
struct Definition;
struct Import;
using Piece = llvm::object::NOSPiece;

/// 名前の参照先。定義（塊の中の位置）、インポート、解けなかった参照のどれか。
struct Target {
  enum class Kind { None, Defined, Import, Unresolved };
  Kind kind = Kind::None;
  /// Defined：定義の塊と位置、名前の旗（NOS_SYM_FUNCTION、NOS_SYM_THREAD）
  Chunk *chunk = nullptr;
  uint64_t offset = 0;
  uint64_t flags = 0;
  /// Defined の IMAGE の名前の定義
  const Definition *definition = nullptr;
  /// Import
  Import *import = nullptr;
  /// Unresolved：誤りの文
  std::string problem;

  bool isDefined() const { return kind == Kind::Defined; }
  bool isImport() const { return kind == Kind::Import; }
};

struct ObjectInput;

/// オブジェクトの塊（docs/nos.md の 5.1）
struct Chunk {
  ObjectInput *file = nullptr;
  uint64_t index = 0;
  const nos_chunk *raw = nullptr;
  /// リンクの全体で数えた翻訳単位の番号
  uint64_t unit = 0;
  llvm::ArrayRef<uint8_t> data;
  llvm::object::NOSSpan<nos_relocation> relocations;
  /// CODE の塊の命令が要る機能の名前（byte の昇順）
  std::vector<llvm::StringRef> features;

  /// 入口、エクスポート、表から届く
  bool live = false;
  /// REPEATABLE の定義を捨てた塊：残した定義の塊
  Chunk *kept = nullptr;
  /// 全部のアーキテクチャーで一つだけ置く塊の組の代表（代表は自分を指す）。組でなければ nullptr
  Chunk *common = nullptr;

  /// 置いた所：Piece の中の位置
  Piece *piece = nullptr;
  uint64_t pieceOffset = 0;
  /// スレッドごとのデータの塊の、区画の中の位置
  uint64_t threadOffset = 0;
  /// 表の塊：オブジェクトの項ごとの、表の中の位置
  std::vector<uint64_t> entryPositions;

  uint64_t kind() const { return raw->kind; }
  uint64_t bytes() const { return raw->bytes; }
  bool isThread() const;
  bool isTable() const { return raw->table != 0; }
  std::string describe() const;
};

/// 捨てた REPEATABLE の定義の塊から、残した定義の塊をたどる
Chunk *keptChunk(Chunk *c);

/// 捨てた REPEATABLE の定義と共通の組を越えた、置く塊
Chunk *placed(Chunk *c);

struct ObjectInput {
  std::string path;
  llvm::object::NOSFile file;
  /// 入力の順（ctx.objects の添字）
  uint64_t order = 0;
  Partition *partition = nullptr;
  llvm::StringRef architecture;
  bool branchTargets = false;
  std::vector<Chunk> chunks;
  llvm::object::NOSSpan<nos_symbol> symbols;
  llvm::object::NOSSpan<nos_obj_import> imports;
  llvm::object::NOSSpan<nos_obj_path> paths;
  /// 名前ごとの参照先（Symbols.cpp が書く）
  std::vector<Target> targets;
  /// このオブジェクトの翻訳単位の番号の始まり
  uint64_t unitBase = 0;
  uint64_t unitCount = 0;
  /// リンカーが中間表現からコードにしたオブジェクト。翻訳単位は、コードにする前に残ると決めた物で、全部残る
  bool compiled = false;

  explicit ObjectInput(llvm::object::NOSFile file) : file(std::move(file)) {}

  llvm::object::NOSKey key(uint64_t symbol) const {
    return file.key(&symbols[symbol]);
  }
  llvm::StringRef name(uint64_t symbol) const { return key(symbol).Name; }
  /// 名前 symbol のインポートの相手のライブラリーの名前
  llvm::StringRef importLibrary(uint64_t symbol) const {
    const nos_obj_import &i = imports[symbols[symbol].import_index];
    return file.text(i.library, i.library_bytes);
  }
  bool importOptional(uint64_t symbol) const {
    return imports[symbols[symbol].import_index].flags & NOS_IMPORT_OPTIONAL;
  }
  std::vector<llvm::StringRef> features(uint64_t first, uint64_t count) const {
    return file.names(first, count);
  }
};

/// 中間表現の翻訳単位一つ（オブジェクトの OBJECT_IR の項：docs/nos.md の 5.7）
struct IRInput {
  /// ファイルのパスと項の番号
  std::string path;
  llvm::object::NOSFile file;
  llvm::StringRef architecture;
  llvm::ArrayRef<uint8_t> module;
  /// 入力の順で、この翻訳単位より前にあるオブジェクトの数
  uint64_t position = 0;

  explicit IRInput(llvm::object::NOSFile file) : file(std::move(file)) {}
};

/// インポートの相手のイメージ
struct LibraryInput {
  std::string path;
  llvm::object::NOSFile file;
  llvm::StringRef name;

  explicit LibraryInput(llvm::object::NOSFile file) : file(std::move(file)) {}
};

/// 入力のファイルを一つ読む。種類は頭の kind で決まる。
void addInputFile(llvm::StringRef path);

/// オブジェクトを入力の最後に足す。
ObjectInput *addObject(llvm::StringRef path, llvm::object::NOSFile f);

/// 名前の参照先の文（誤りの文に使う）
std::string describeSymbol(const ObjectInput &file, uint64_t symbol);

/// 書き換えの項の場所の文（誤りの文に使う）
std::string describeRelocation(const Chunk &c, const nos_relocation &r);

} // namespace lld::nos

#endif
