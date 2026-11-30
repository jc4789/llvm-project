//===------ NOSLinkGraphBuilder.h - .NOBJ LinkGraph builder -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LIB_EXECUTIONENGINE_JITLINK_NOSLINKGRAPHBUILDER_H
#define LIB_EXECUTIONENGINE_JITLINK_NOSLINKGRAPHBUILDER_H

#include "llvm/ADT/DenseMap.h"
#include "llvm/ExecutionEngine/JITLink/JITLink.h"
#include "llvm/Object/NOS.h"
#include "llvm/Support/Error.h"
#include <cstdint>
#include <memory>
#include <vector>

namespace llvm {
namespace jitlink {

/// Architecture-independent LinkGraph builder for Nocturne 64-bit .NOBJ files.
class NOSLinkGraphBuilder {
public:
  NOSLinkGraphBuilder(const object::NOSObjectFile &Obj,
                      std::shared_ptr<orc::SymbolStringPool> SSP, Triple TT,
                      SubtargetFeatures Features, StringRef FileName,
                      LinkGraph::GetEdgeKindNameFunction GetEdgeKindName);
  virtual ~NOSLinkGraphBuilder();

  Expected<std::unique_ptr<LinkGraph>> buildGraph();

protected:
  virtual Error addRelocations() = 0;

  Block *getGraphBlock(uint64_t ChunkIndex) const {
    return ChunkIndex < GraphBlocks.size() ? GraphBlocks[ChunkIndex] : nullptr;
  }

  uint64_t getChunkBlockOffset(uint64_t ChunkIndex) const {
    return ChunkIndex < ChunkBlockOffsets.size() ? ChunkBlockOffsets[ChunkIndex]
                                                 : 0;
  }

  Symbol *getGraphSymbol(uint64_t SymIndex) const {
    return SymIndex < GraphSymbols.size() ? GraphSymbols[SymIndex] : nullptr;
  }

  Section &getOrCreateSection(StringRef Name, orc::MemProt Prot);
  Symbol &getOrCreateImageHeaderSymbol();
  Symbol &getOrCreateThreadIndexSymbol();

  const object::NOSObjectFile &Obj;
  std::unique_ptr<LinkGraph> G;

  std::vector<Block *> GraphBlocks;
  std::vector<uint64_t> ChunkBlockOffsets;
  std::vector<Symbol *> GraphSymbols;

private:
  Error graphifyChunks();
  Error graphifySymbols();

  Symbol *ImageHeaderSym = nullptr;
  Symbol *ThreadIndexSym = nullptr;
};

} // end namespace jitlink
} // end namespace llvm

#endif // LIB_EXECUTIONENGINE_JITLINK_NOSLINKGRAPHBUILDER_H
