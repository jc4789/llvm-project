//===- Symbols.h ----------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// シンボルと、グローバルのシンボルの表。解決の規則：
//   - GLOBAL の定義が二つあればエラー。GLOBAL は WEAK に勝ち、WEAK どうしは
//     先の定義が残る。
//   - アーカイブのメンバーと --start-lib のオブジェクトの定義は遅延の定義で、
//     WEAK でない参照があった時に、そのファイルを読む。
//   - オブジェクトとアーカイブに定義の無いシンボルは、リンクの入力のイメージの
//     エクスポートと転送の項で解決し、インポートにする（Images.cpp）。契約の
//     宣言への参照（オブジェクトの CONTRACT_SYMBOLS）は、書かれたプロバイダーの
//     エクスポートからだけ解決し、since が違えばエラー。
//   - WEAK の参照だけで定義もエクスポートも無いシンボルは 0。
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_SYMBOLS_H
#define LLD_NOS_SYMBOLS_H

#include "Config.h"
#include "llvm/ADT/CachedHashString.h"
#include "llvm/ADT/DenseMap.h"
#include <cstdint>
#include <vector>

namespace lld::nos {

class ArchiveFile;
class ImageFile;
class Section;

constexpr uint32_t noIndex = UINT32_MAX;

// 定義の無いシンボルを結ぶ先。
struct ImportTarget {
  // エクスポートか転送の項を見つけた入力のイメージと、その PROVIDES の番号。
  // image が null なら、自分の提供者へのインポート（NOS_IMPORT_OWN）で、
  // provider は使わず、ownProvider が自分の --exports の行のプロバイダー。
  const ImageFile *image = nullptr;
  uint32_t provider = 0;
  llvm::StringRef ownProvider;
  // 見つけた項の since。
  uint32_t since = 0;
};

// 契約の宣言への参照（nos.h の struct nos_contract_symbol）。
struct ContractReference {
  llvm::StringRef provider;
  uint32_t major = 0;
  uint32_t since = 0;
  // 最初に書いたオブジェクト（診断）。
  const ObjectFile *file = nullptr;
};

class Symbol {
public:
  enum class Kind : uint8_t {
    Undefined,  // 参照だけ
    Lazy,       // アーカイブのメンバーか --start-lib のオブジェクトの定義
    Defined,    // セクションの中
    Absolute,   // 値そのもの
    ArrayFirst, // __section_first_<名前>（リンカーの定義）
    ArrayEnd,   // __section_end_<名前>（リンカーの定義）
    TlsBase,    // _TLS_MODULE_BASE_：TLS ブロックの先頭（リンカーの定義）
    ImageBase,  // __dso_handle：イメージのベース（リンカーの定義）
  };

  bool isDefinedHere() const {
    return kind == Kind::Defined || kind == Kind::Absolute ||
           kind == Kind::ArrayFirst || kind == Kind::ArrayEnd ||
           kind == Kind::TlsBase || kind == Kind::ImageBase;
  }
  // 診断の名前：ローカルのシンボルはファイルの名前を添える。
  std::string describe() const;

  llvm::StringRef name;
  Kind kind = Kind::Undefined;
  uint8_t binding = NOS_BINDING_GLOBAL; // 定義の binding
  // 定義の type。定義が無ければ参照の type。
  uint8_t type = NOS_SYMBOL_NONE;
  // 定義の visibility の中で一番狭いもの。参照の visibility は意味を持たない
  // （nos.h の enum nos_visibility の上の注釈）ので、入れない。
  uint8_t visibility = NOS_VISIBILITY_EXPORTABLE;
  bool local = false;
  // 参照があった（WEAK を含む）。
  bool referenced = false;
  // WEAK でない参照があった。
  bool strongReference = false;
  // 定義したファイル（Lazy なら読むファイル）。
  ObjectFile *file = nullptr;
  Section *section = nullptr;
  uint64_t value = 0;
  uint64_t size = 0;
  // Lazy の定義がアーカイブのメンバーなら、そのアーカイブとメンバーの番号。
  ArchiveFile *archive = nullptr;
  uint32_t member = 0;
  // ArrayFirst と ArrayEnd の配列。
  NamedArray *array = nullptr;

  // リロケーションの走査（Relocations.cpp）が書く。
  uint32_t slot = noIndex;           // スロットの番号
  uint32_t thunk = noIndex;          // インポートのサンクの番号
  uint32_t descriptor = noIndex;     // TLS のディスクリプターの番号
  // インポートの行き先（Images.cpp の resolveImages が書く）。null なら
  // インポートでない。
  const ImportTarget *import = nullptr;
  // 契約の宣言への参照。オブジェクトの間で同じ（InputFiles.cpp が確かめる）。
  const ContractReference *contract = nullptr;
  // 部分リンクの出力のシンボルの番号（Partial.cpp が書く）。
  uint32_t outputIndex = noIndex;
};

class SymbolTable {
public:
  Symbol *find(llvm::StringRef name) const;
  // 無ければ参照の無い Undefined を作る。
  Symbol *insert(llvm::StringRef name);
  // オブジェクトの参照。WEAK でなく、定義が遅延なら、そのファイルを読む。
  // リンカー自身の参照（-u、エントリーポイント）の type は NONE。
  void reference(Symbol *s, bool weak, uint8_t type);
  // オブジェクトの定義（section が null なら ABSOLUTE）。
  void define(Symbol *s, ObjectFile *file, Section *section, uint64_t value,
              uint64_t size, uint8_t binding, uint8_t type, uint8_t visibility);
  // 遅延の定義（アーカイブのメンバーなら archive と member）。
  void defineLazy(Symbol *s, ObjectFile *file, ArchiveFile *archive,
                  uint32_t member);
  // リンカーの定義（ArrayFirst、ArrayEnd、TlsBase、ImageBase）。ファイルを全部読んだ後、
  // 参照されたシンボルだけに作る。ファイルも定義していればエラー。
  void defineLinker(Symbol *s, Symbol::Kind kind, NamedArray *array);

  // 作った順の全部のシンボル。
  const std::vector<Symbol *> &symbols() const { return order; }
  // 読むことになったファイル。Driver が順に読む。
  std::vector<ObjectFile *> pending;

private:
  void fetch(Symbol *s);

  llvm::DenseMap<llvm::CachedHashStringRef, Symbol *> map;
  std::vector<Symbol *> order;
};

} // namespace lld::nos

#endif
