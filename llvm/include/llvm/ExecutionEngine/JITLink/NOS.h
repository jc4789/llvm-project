//===--------- NOS.h - Generic JIT link functions for .NOS ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOBJ（Nocturne の docs/nos.md の 5 章）を JIT で結ぶ。オブジェクトは common/nos_read.h の読み手で確かめ
// （object::NOSFile）、グラフはイメージの規則のとおりに作る：インポートは語を通り、関数の任意の道の語は下限の道に
// 結び、巻き戻しの記録はコードを入れる時（n_code_install）に渡す表（docs/nos.md の 7 章の「実行時に作るコード」）に
// なる。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_EXECUTIONENGINE_JITLINK_NOS_H
#define LLVM_EXECUTIONENGINE_JITLINK_NOS_H

#include "llvm/ADT/StringRef.h"
#include "llvm/ExecutionEngine/JITLink/JITLink.h"
#include "llvm/ExecutionEngine/Orc/Shared/ExecutorAddress.h"
#include "llvm/Object/NOS.h"
#include "llvm/Support/Compiler.h"
#include <cstdint>
#include <optional>
#include <string>

namespace llvm {
namespace jitlink {

/// グラフのセクションの名前のうち、グラフの外（ORC の土台、道具）が引く物。名前は C の識別子でない。
/// CONSTRUCTORS の表の塊（docs/nos.md の 3.7）。項の書き換えの相手が、走らせる関数である。
inline constexpr StringRef NOSConstructorsSectionName = "$__NOS_CONSTRUCTORS";
/// インポートの語と道の語（docs/nos.md の 3.4、3.12）。語ごとに一つのブロックで、書き換えの相手が語の値である。
inline constexpr StringRef NOSWordsSectionName = "$__NOS_WORDS";
/// スレッドごとのデータのテンプレート（docs/nos.md の 3.6）。実行側の記憶に置かない（NoAlloc）。ブロックは一つで、
/// 中身は getNOSThreadData が読む。
inline constexpr StringRef NOSThreadTemplateSectionName = "$__NOS_THREAD";
/// 語 thread_index（読み取り専用の 8 byte。ブロックは一つ）。
inline constexpr StringRef NOSThreadIndexSectionName = "$__NOS_THREAD_INDEX";
/// n_code_install の表 unwind（struct nos_unwind の並び）と unwind_descs（struct nos_unwind_frame と保たれるレジスターの
/// 語の並び）。項ごとに一つのブロック。
inline constexpr StringRef NOSUnwindSectionName = "$__NOS_UNWIND";
inline constexpr StringRef NOSUnwindDescsSectionName = "$__NOS_UNWIND_DESCS";

/// インポート（docs/nos.md の 3.4）の ORC の名前：0xFF、ライブラリーの名前、0xFF、名前、0xFF、呼び出しの形の印の
/// bytes（形の無い印は空）。名前は厳密な UTF-8 で byte 0xFF を含まないので、区切りは一意に読める。インポートは、
/// 書かれたライブラリーの中だけで、名前と形の組で引く。
LLVM_ABI std::string getNOSImportName(StringRef Library, StringRef Name,
                                      StringRef Shape);

struct NOSImportName {
  StringRef Library;
  StringRef Name;
  StringRef Shape;
};

/// getNOSImportName の形の名前を分ける。インポートの名前でなければ std::nullopt。
LLVM_ABI std::optional<NOSImportName> parseNOSImportName(StringRef Name);

/// オブジェクトのシンボルのグラフの外への見え方：範囲 IMAGE で、読み込む塊に定義があり、スレッドごとのデータでない
/// 名前だけが見える（スレッドごとのデータの位置はグラフのテンプレートの中だけで意味を持つ）。
LLVM_ABI Scope getNOSSymbolScope(const object::NOSFile &File,
                                 const nos_symbol &Symbol);

/// オブジェクトが、JIT の読み込みで走らせる関数（CONSTRUCTORS の表の塊）を持つか。
LLVM_ABI bool hasNOSInitializers(const object::NOSFile &File);

/// グラフの基 B（docs/nos.md の 5.4 の IMAGE64 と、巻き戻しの記録の位置の基準）：確保したブロックの一番低い番地。
/// 確保の後に意味を持つ。コードを入れる者（n_code_install）は、この番地を入れの番地 address にする。
LLVM_ABI orc::ExecutorAddr getNOSGraphBase(LinkGraph &G);

/// n_code_install の一つの表：番地の範囲と 1 項の大きさ。無ければ範囲が空。
struct NOSCodeTable {
  orc::ExecutorAddrRange Range;
  uint64_t EntryBytes = 0;
};

/// n_code_install に渡す巻き戻しの表（docs/nocturne-native-abi.md の §0・§7）。どちらも読み取りだけのブロックの並びで、
/// 中の位置は getNOSGraphBase からの差、unwind は start の昇順。確保の後に意味を持ち、中身は書き換えの後に決まる。
struct NOSCodeTables {
  NOSCodeTable Unwind;
  NOSCodeTable UnwindDescs;
};
LLVM_ABI Expected<NOSCodeTables> getNOSCodeTables(LinkGraph &G);

/// グラフのスレッドごとのデータ（docs/nos.md の 3.6）。グラフのコードが語 thread_index を読む時に有る。
struct NOSThreadData {
  /// 語 thread_index の 8 byte のブロック。実行側のプロセスが割り当てた番号を、書き換えの後、確保した記憶へ入れる前に
  /// 書く。
  Block *IndexWord = nullptr;
  /// テンプレート：初めの値（書き換えの後の中身）と、後ろを 0 にした全体の大きさと揃え。
  ArrayRef<char> Initial;
  uint64_t TotalBytes = 0;
  uint64_t Align = 1;
};
/// 書き換えの後に意味を持つ。語 thread_index が無ければ std::nullopt。
LLVM_ABI Expected<std::optional<NOSThreadData>> getNOSThreadData(LinkGraph &G);

/// Create a LinkGraph from a .NOBJ relocatable object.
///
/// Note: The graph does not take ownership of the underlying buffer, nor copy
/// its contents. The caller is responsible for ensuring that the object buffer
/// outlives the graph.
LLVM_ABI Expected<std::unique_ptr<LinkGraph>>
createLinkGraphFromNOSObject(MemoryBufferRef ObjectBuffer,
                             std::shared_ptr<orc::SymbolStringPool> SSP);

/// Link the given .NOS LinkGraph.
LLVM_ABI void link_NOS(std::unique_ptr<LinkGraph> G,
                       std::unique_ptr<JITLinkContext> Ctx);

} // end namespace jitlink
} // end namespace llvm

#endif // LLVM_EXECUTIONENGINE_JITLINK_NOS_H
