//===- NOSLinkGraphBuilder.h - .NOS LinkGraph builder -----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS のオブジェクトから LinkGraph を作る、マシンに依らない部分。グラフの
// セクションの名前の規則は llvm/ExecutionEngine/JITLink/NOS.h にある。
//
//===----------------------------------------------------------------------===//

#ifndef LIB_EXECUTIONENGINE_JITLINK_NOSLINKGRAPHBUILDER_H
#define LIB_EXECUTIONENGINE_JITLINK_NOSLINKGRAPHBUILDER_H

#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ExecutionEngine/JITLink/JITLink.h"
#include "llvm/ExecutionEngine/JITLink/NOS.h"
#include "llvm/Object/NOS.h"
#include <vector>

namespace llvm {
namespace jitlink {

/// TLS でないセクション一つがブロック一つになる。TLS_DATA と TLS_ZERO の
/// セクションは全部で一つのブロック（TLS ブロックのテンプレート。NOS.h の
/// NOSTLSTemplateSectionName）の、TLS ブロックの中のオフセットに並ぶ。ブロックは、
/// グラフのセクションごとに続けて並び、グラフの中で重ならないアドレスを持つ
/// （EH フレームの段が CIE をアドレスで引き、DWARF の部分の中のオフセットが
/// ブロックのアドレスの差になるため）。マシンの部分は、リロケーションを辺にする。
class NOSLinkGraphBuilder {
public:
  virtual ~NOSLinkGraphBuilder();
  Expected<std::unique_ptr<LinkGraph>> buildGraph();

protected:
  NOSLinkGraphBuilder(const object::NOSObjectFile &Obj,
                      std::shared_ptr<orc::SymbolStringPool> SSP, Triple TT,
                      SubtargetFeatures Features,
                      LinkGraph::GetEdgeKindNameFunction GetEdgeKindName);

  LinkGraph &getGraph() const { return *G; }
  const object::NOSObjectFile &getObject() const { return Obj; }

  /// リロケーション R（セクション SectionIndex の、ブロック B の中のオフセット
  /// Offset）を辺にする。Target は R.symbol のグラフのシンボル。
  virtual Error addRelocation(const nos_relocation &R, uint32_t SectionIndex,
                              Block &B, uint64_t Offset, Symbol &Target) = 0;
  /// リロケーションの種類の名前（エラーの文のため）。
  virtual StringRef getRelocationName(uint32_t Kind) const = 0;

  /// シンボル SymbolIndex（TLS のシンボル）の、TLS ブロックの中のオフセットを
  /// 値に持つ絶対シンボル。TLS ブロックは、TLS_DATA のセクションを入力の順に、
  /// 続けて TLS_ZERO のセクションを入力の順に、それぞれのアラインメントで
  /// 並べたもの。
  Expected<Symbol &> getTLSOffsetSymbol(const nos_relocation &R,
                                        uint32_t SectionIndex);

  /// R.symbol（このオブジェクトの TLS のシンボル）の TLS のディスクリプター
  /// （NOS.h の NOSTLSDescriptorSectionName の 16 byte のブロック）の先頭の
  /// シンボル。1 語目は 0、2 語目は TLS ブロックの中のオフセットで、実行側の
  /// プラグインが fixup の後に、解決の関数の番地と TLS の番号を書く。
  Expected<Symbol &> getTLSDescriptor(const nos_relocation &R,
                                      uint32_t SectionIndex);

  /// シンボル SymbolIndex（DEBUG のセクションの中）のアドレスから、その DWARF
  /// の部分の中のオフセットを得るために足す値（部分の先頭のアドレスの符号を
  /// 変えたもの）。
  Expected<int64_t> getDwarfPartBias(const nos_relocation &R,
                                     uint32_t SectionIndex);

  /// リロケーション R についてのエラー。
  Error relocationError(const nos_relocation &R, uint32_t SectionIndex,
                        const Twine &Why) const;

private:
  void discardDuplicateGroups();
  Error graphifySections();
  Error graphifySymbols();
  void keepAlive();
  Error graphifyRelocations();

  /// セクションの先頭の、名前の無いシンボル（KeepAlive の辺の行き先）。
  Symbol &getBlockStartSymbol(uint32_t SectionIndex);

  const object::NOSObjectFile &Obj;
  std::unique_ptr<LinkGraph> G;

  /// セクションごとのブロック。グラフに入らないセクション（DECLARATION、
  /// BLOB、捨てたグループ）は空。TLS のセクションは全部 TLS ブロックの
  /// テンプレート。
  std::vector<Block *> Blocks;
  /// セクションの先頭の、ブロックの中のオフセット（TLS のセクションは TLS
  /// ブロックの中のオフセット、ほかは 0）。
  std::vector<uint64_t> BlockOffsets;
  /// 同じ名前の先のグループに負けて捨てたセクション。
  std::vector<bool> Discarded;
  /// TLS のセクションの、TLS ブロックの中のオフセット。
  std::vector<uint64_t> TLSOffsets;
  std::vector<Symbol *> BlockStartSymbols;
  /// シンボルごとのグラフのシンボル。ファイルのシンボル、グラフに入らない
  /// セクションのシンボル、捨てたセクションのローカルなシンボルは空。
  std::vector<Symbol *> GraphSymbols;
  DenseMap<uint32_t, Symbol *> TLSOffsetSymbols;
  /// TLS のシンボルごとのディスクリプター。
  DenseMap<uint32_t, Symbol *> TLSDescriptors;
  /// まだどのブロックも使っていないアドレス（ディスクリプターのブロックが使う）。
  uint64_t NextAddress = 0;
  /// グラフのセクションの先頭のアドレス（DWARF の部分の中のオフセット）。
  DenseMap<const Section *, uint64_t> SectionStarts;
};

} // end namespace jitlink
} // end namespace llvm

#endif // LIB_EXECUTIONENGINE_JITLINK_NOSLINKGRAPHBUILDER_H
