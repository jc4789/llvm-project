//===------ NOSLinkGraphBuilder.h - .NOBJ LinkGraph builder -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOBJ からグラフを作る、アーキテクチャーに依らない部分と、アーキテクチャーごとの部分が与える物。
//
//===----------------------------------------------------------------------===//

#ifndef LIB_EXECUTIONENGINE_JITLINK_NOSLINKGRAPHBUILDER_H
#define LIB_EXECUTIONENGINE_JITLINK_NOSLINKGRAPHBUILDER_H

#include "llvm/ExecutionEngine/JITLink/JITLink.h"
#include "llvm/Object/NOS.h"
#include "llvm/Support/Error.h"
#include "llvm/TargetParser/Triple.h"
#include <cstdint>
#include <memory>

namespace llvm {
namespace jitlink {

/// docs/nos.md の 5.4 の、番地から決まる式。S は相手の番地、A は加数、P は場所の番地、B はグラフの基
/// （getNOSGraphBase）。スレッドごとのデータの中の位置 T(S) は、グラフを作る時に決まるので、辺にならない。
enum NOSFormula : unsigned {
  NOSAbsolute64, // S + A（64 bit）
  NOSRelative32, // S + A - P（符号付きの 32 bit）
  NOSRelative64, // S + A - P（64 bit）
  NOSImage64,    // S + A - B（64 bit）
  NOSFormulaCount
};

/// アーキテクチャーごとの部分（NOS_<アーキテクチャー>.cpp）が与える物。
struct NOSArchitecture {
  Triple::ArchType Arch;
  /// 式ごとの辺の種類（NOSFormula の順）。
  Edge::Kind Edges[NOSFormulaCount];
  LinkGraph::GetEdgeKindNameFunction EdgeKindName;
  void (*Link)(std::unique_ptr<LinkGraph> G,
               std::unique_ptr<JITLinkContext> Ctx);
};

extern const NOSArchitecture NOSArchitecture_x86_64;

/// File（Buffer を nos_read で確かめた物）のグラフを作る。ブロックの中身は Buffer を指すので、Buffer はグラフより長く
/// 生きる。
Expected<std::unique_ptr<LinkGraph>>
buildNOSLinkGraph(const object::NOSFile &File, MemoryBufferRef Buffer,
                  std::shared_ptr<orc::SymbolStringPool> SSP,
                  const NOSArchitecture &Arch);

/// アーキテクチャーに依らない段：確保の後に巻き戻しの表の frame_desc を書き、書き換えの後に表を start の昇順に並べて
/// 確かめる。
void addNOSPasses(PassConfiguration &Config);

} // end namespace jitlink
} // end namespace llvm

#endif // LIB_EXECUTIONENGINE_JITLINK_NOSLINKGRAPHBUILDER_H
