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
// common/nos.h の写し）。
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
#include <vector>

namespace lld::nos {

// .NOS は little endian で、構造体は nos.h の C
// の構造体をそのまま読み書きする。
static_assert(llvm::endianness::native == llvm::endianness::little,
              "nos-link は little endian のホストで動く");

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

// --imports と --exports の一行：プロバイダーの名前とシンボルの名前。
struct ListedName {
  llvm::StringRef provider;
  llvm::StringRef name;
};

// --kernel-range の一つ：KERNEL のエントリー一つ分。
struct KernelRange {
  uint32_t levels;
  uint64_t imageLow, imageHigh, directLow, directHigh;
};

struct Config {
  OutputKind kind = OutputKind::Program;
  llvm::StringRef output;
  llvm::StringRef entry;
  std::vector<llvm::StringRef> searchPaths;
  std::vector<llvm::StringRef> undefined;
  // ドライバーのインポートの候補：シンボルの名前からプロバイダーの名前。
  llvm::DenseMap<llvm::CachedHashStringRef, llvm::StringRef> imports;
  std::vector<ListedName> exports;
  // 部分リンクで残すグローバルのシンボル。一覧が無ければ全部を残す。
  llvm::DenseSet<llvm::CachedHashStringRef> keepGlobals;
  bool keepAllGlobals = true;
  std::vector<KernelRange> kernelRanges;
  bool strip = false;
};

// ドライバーの、RELOCATED に置くセクションの中の ABS64 のインポート：その
// 8 byte がインポートのスロットになる。
struct DataImport {
  Section *section;
  uint64_t offset;
  int64_t addend;
  Symbol *sym;
};

// リンク全体の状態。メンバーごとに書く段は一つ（コメントの段）。
struct Ctx {
  Config arg;
  // Driver：シンボルの表。
  SymbolTable *symtab = nullptr;
  // Driver：読み込んだオブジェクト（--start-lib とアーカイブのメンバーは、
  // 取り出した順に後ろへ）。
  std::vector<ObjectFile *> objects;
  // GLOBAL か WEAK のシンボルが名づけるグループ（NOS_SELECT_ANY）の名前と、
  // それを最初に持ったオブジェクト。
  llvm::DenseMap<llvm::CachedHashStringRef, ObjectFile *> groupOwners;
  // 名前付きの配列：名前が C の識別子の CODE、CONSTANT、DATA、ZERO の
  // セクション。最初に現れた順。
  llvm::MapVector<llvm::CachedHashStringRef, NamedArray *> arrays;
  // ライブラリーの TLS のディスクリプターの解決の関数（NOS_TLS_RESOLVER）。
  // ディスクリプターを使うオブジェクトを読んだ時に参照する。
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
};

} // namespace lld::nos

#endif
