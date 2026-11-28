//===- Config.h -----------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// nos-link の引数と、リンク全体で共有する入力（読んだオブジェクト、シンボル
// テーブル、名前付きの配列）。形式は llvm/BinaryFormat/nos.h（Nocturne の
// common/nos.h のコピー）。
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_CONFIG_H
#define LLD_NOS_CONFIG_H

#include "llvm/ADT/CachedHashString.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/MapVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/Support/Endian.h"
#include <cstdint>
#include <string>
#include <vector>

namespace lld::nos {

// .NOS は little endian で、構造体は nos.h の C の構造体を
// そのまま読み書きする。
static_assert(llvm::endianness::native == llvm::endianness::little,
              "nos-link は little endian のホストで動く");

class ImageFile;
class ObjectFile;
class Section;
class Symbol;
class SymbolTable;
class SlotsChunk;
class ThunksChunk;
class DescriptorsChunk;
class MergedChunk;
class UnwindChunk;
class UnwindIndexChunk;
struct NamedArray;

// 出力の種類（--kind）。
enum class OutputKind { Program, Library, Driver, Kernel, Object, Uefi };

// --exports の一行（docs/nos.md の 10 章の nos-link）。
struct ExportRow {
  llvm::StringRef provider;
  // エクスポートする名前。
  llvm::StringRef name;
  // 定義のシンボル（definition=。無ければ name）。転送の行は空。
  llvm::StringRef definition;
  uint32_t since = 0;
  uint32_t flags = 0; // NOS_EXPORT_*
  // 転送の先のプロバイダー（forward=）。空でなければ転送の行。
  llvm::StringRef forward;
  // 診断の場所：「一覧のファイル:行」。
  std::string where;
  bool isForward() const { return !forward.empty(); }
};

struct Config {
  OutputKind kind = OutputKind::Program;
  llvm::StringRef output;
  llvm::StringRef entry;
  std::vector<llvm::StringRef> searchPaths;
  std::vector<llvm::StringRef> undefined;
  std::vector<ExportRow> exports;
  // 部分リンクで残すグローバルのシンボル。一覧が無ければ全部を残す。
  llvm::DenseSet<llvm::CachedHashStringRef> keepGlobals;
  bool keepAllGlobals = true;
  bool strip = false;
};

// CONSTANT（RELOCATED に置く）か DATA のセクションの中の ABS64 のインポート：
// その 8 byte がインポートの slot になる。
struct DataImport {
  Section *section;
  uint64_t offset;
  int64_t addend;
  Symbol *sym;
};

// プログラムが定義した、入力のイメージの置き換えられるエクスポートの名前
// （NOS_IMAGE_REPLACEMENTS の項になる）。
struct Replacement {
  Symbol *definition;
  // 置き換えるエクスポートを見つけた入力のイメージと、その PROVIDES の番号。
  const ImageFile *image;
  uint32_t provider;
  uint32_t since;
};

// リンク全体の状態。メンバーごとに書く段は一つ（コメントの段）。
struct Ctx {
  Config arg;
  // Driver：シンボルの表。
  SymbolTable *symtab = nullptr;
  // Driver：読み込んだオブジェクト（--start-lib とアーカイブのメンバーは、
  // 取り出した順に後ろへ）。
  std::vector<ObjectFile *> objects;
  // Driver：リンクの入力のイメージ（.NLIB、.NKRN、プロバイダーを提供する
  // .NOS）。コマンドラインの順。
  std::vector<ImageFile *> images;
  // Images（resolveImages）：プログラムが置き換える名前。
  std::vector<Replacement> replacements;
  // GLOBAL か WEAK のシンボルが名づけるグループ（NOS_GROUP_FIRST）の名前と、
  // それを最初に持ったオブジェクト。
  llvm::DenseMap<llvm::CachedHashStringRef, ObjectFile *> groupOwners;
  // Driver：名前付きの配列。読み込みが、名前が C の識別子の CODE、CONSTANT、
  // DATA、ZERO のセクションから作り（最初に現れた順）、リンカーの定義
  // （defineLinkerSymbols）が、参照があって入力の無い名前をセクションの無い
  // 配列として後ろに足す。
  llvm::MapVector<llvm::CachedHashStringRef, NamedArray *> arrays;
  // ライブラリーの TLS のディスクリプターの解決の関数（NOS_TLS_RESOLVER）。
  // ディスクリプターを使うオブジェクトを読んだ時に参照する。中核の
  // ライブラリーのエクスポートで、インポートになる。
  Symbol *tlsResolver = nullptr;

  // Relocations（走査）：合成の塊と、走査で決まること。
  SlotsChunk *slots = nullptr;
  ThunksChunk *thunks = nullptr;
  DescriptorsChunk *descriptors = nullptr;
  std::vector<DataImport> dataImports;
  bool tlsTemplateRelocated = false;
  // Synthetic（mergeSections）：まとめた MERGE のセクション。
  std::vector<MergedChunk *> merged;
  // Unwind（buildUnwind）：アンワインドの表と索引。
  UnwindChunk *unwind = nullptr;
  UnwindIndexChunk *unwindIndex = nullptr;
  // Layout：TLS ブロックの大きさを tls_align に丸めた値。プログラムの TLS
  // ブロックはスレッドポインターのすぐ下にあるので、S - TP は
  // （S の TLS ブロック内のオフセット）- tlsSpan。
  uint64_t tlsSpan = 0;

  // プロセスの中で動くイメージ（init、fini、TLS、アンワインドを持てる）。
  bool runsInProcess() const {
    return arg.kind == OutputKind::Program || arg.kind == OutputKind::Library;
  }
  // インポートを持てるイメージ（docs/nos.md の 5.4）。
  bool canImport() const {
    return runsInProcess() || arg.kind == OutputKind::Driver;
  }
};

} // namespace lld::nos

#endif
