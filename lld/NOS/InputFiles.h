//===- InputFiles.h -------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS のオブジェクトとアーカイブを読む。入力は信頼しない：範囲、enum の値、
// 拡張の規則（nos.h の先頭）を全部確かめ、壊れたファイルはエラーにする。
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_INPUTFILES_H
#define LLD_NOS_INPUTFILES_H

#include "Chunks.h"
#include "Config.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/MemoryBufferRef.h"
#include <optional>
#include <vector>

namespace lld::nos {

class Symbol;

// スライスの中のテーブルの記述（nos_table の知る分）。
struct TableRef {
  uint32_t type = 0;
  uint32_t flags = 0;
  uint32_t entryBytes = 0;
  uint64_t offset = 0;
  uint64_t bytes = 0;
  bool present = false;
  uint64_t count() const { return entryBytes ? bytes / entryBytes : bytes; }
};

// ファイルの先頭がコンテナの magic なら、その kind。
std::optional<uint32_t> nosKind(llvm::ArrayRef<uint8_t> file);

class ObjectFile {
public:
  // name は診断の名前（アーカイブのメンバーは「アーカイブ(メンバー)」）。
  ObjectFile(llvm::ArrayRef<uint8_t> file, llvm::StringRef name)
      : file(file), name(name) {}

  // コンテナ、スライスのヘッダー、テーブルの一覧、シンボルを確かめる。
  bool open();
  // WEAK か GLOBAL で定義するシンボルの名前（遅延の定義にする）。
  std::vector<llvm::StringRef> definedNames() const;
  // セクションとリロケーションを読み、グループを決め、シンボルを表に入れる。
  bool load(Ctx &ctx);

  llvm::StringRef symbolName(uint32_t index) const;

  llvm::ArrayRef<uint8_t> file;
  llvm::StringRef name;
  // --start-lib の中のファイルで、まだ読んでいない。
  bool lazy = false;
  bool fetched = false;
  bool loaded = false;

  llvm::ArrayRef<uint8_t> slice;
  std::vector<uint16_t> features;
  std::vector<Section *> sections;
  // オブジェクトのシンボルの番号から、ローカルのシンボルか表のシンボル。
  std::vector<Symbol *> symbols;
  // グループごとに、負けたか。
  std::vector<bool> groupDiscarded;
  std::vector<nos_group> groups;

private:
  bool readTables();
  bool readSections();
  bool readRelocations(Section *sec, const nos_section &raw);
  bool checkSymbols();
  void resolveGroups(Ctx &ctx);
  void addSymbols(Ctx &ctx);
  bool fail(const llvm::Twine &why) const;

  TableRef strings, sectionTable, symbolTable, relocationTable, groupTable;
  std::vector<nos_symbol> rawSymbols;
  std::vector<nos_section> rawSections; // load の間だけ
};

class ArchiveFile {
public:
  ArchiveFile(llvm::ArrayRef<uint8_t> file, llvm::StringRef name)
      : file(file), name(name) {}

  // コンテナ、ヘッダー、メンバー、インデックスを確かめ、インデックスの名前を
  // 遅延の定義にする。
  bool open(Ctx &ctx);
  // メンバーを取り出す。取り出し済みか、読めなければ null。
  ObjectFile *extract(uint32_t member);

  llvm::ArrayRef<uint8_t> file;
  llvm::StringRef name;

private:
  bool fail(const llvm::Twine &why) const;

  llvm::ArrayRef<uint8_t> slice;
  std::vector<nos_member> members;
  std::vector<bool> extracted;
  llvm::StringRef strings;
};

} // namespace lld::nos

#endif
