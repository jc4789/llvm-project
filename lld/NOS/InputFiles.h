//===- InputFiles.h -------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS のオブジェクト、アーカイブ、リンクの入力のイメージを読む。入力は信頼
// しない：範囲、enum の値、拡張の規則（nos.h の先頭）を全部確かめ、壊れた
// ファイルはエラーにする。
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
  bool checkContracts();
  void resolveGroups(Ctx &ctx);
  void addSymbols(Ctx &ctx);
  bool fail(const llvm::Twine &why) const;

  TableRef strings, sectionTable, symbolTable, relocationTable, groupTable,
      contractTable;
  std::vector<nos_symbol> rawSymbols;
  // 契約の宣言への参照（CONTRACT_SYMBOLS）。symbol の昇順。
  std::vector<nos_contract_symbol> contracts;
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

// リンクの入力のイメージ（.NLIB、.NKRN、プロバイダーを提供する .NOS）。読む
// のは x86-64 のスライスの最初の一つの、プロバイダー、エクスポート、転送だけ
// （どのスライスも同じエクスポートを持つ）。
class ImageFile {
public:
  struct Provider {
    llvm::StringRef name;
    uint32_t major = 0;
    uint32_t minor = 0;
    uint32_t flags = 0; // PROVIDES の NOS_PROVIDER_*。REQUIRES では 0
  };
  // エクスポートか転送の項。
  struct Export {
    uint32_t provider; // PROVIDES の番号
    llvm::StringRef name;
    uint32_t since;
    uint32_t flags; // NOS_EXPORT_*。転送の項は 0
    bool forward;
    uint32_t target; // 転送の項の REQUIRES の番号
  };

  ImageFile(llvm::ArrayRef<uint8_t> file, llvm::StringRef name)
      : file(file), name(name) {}

  // コンテナ、スライス、テーブルの一覧と、読むテーブルの中身を確かめる。
  bool open();
  // name の (major) のプロバイダーの PROVIDES の番号。無ければ -1。
  int provideIndex(llvm::StringRef provider, uint32_t major) const;

  llvm::ArrayRef<uint8_t> file;
  llvm::StringRef name;
  uint32_t kind = 0; // NOS_KIND_PROGRAM、LIBRARY、KERNEL
  std::vector<Provider> provides;
  std::vector<Provider> required;
  // EXPORTS の項、続いて FORWARDS の項。
  std::vector<Export> exports;

private:
  bool fail(const llvm::Twine &why) const;
};

} // namespace lld::nos

#endif
