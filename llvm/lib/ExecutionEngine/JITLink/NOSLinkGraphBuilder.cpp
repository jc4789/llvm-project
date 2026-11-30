//===------ NOSLinkGraphBuilder.cpp - .NOBJ LinkGraph builder -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "NOSLinkGraphBuilder.h"
#include "llvm/ExecutionEngine/JITLink/NOS.h"
#include "llvm/Support/Alignment.h"
#include "llvm/Support/Debug.h"
#include <algorithm>
#include <cstring>

#define DEBUG_TYPE "jitlink"

namespace llvm {
namespace jitlink {

NOSLinkGraphBuilder::NOSLinkGraphBuilder(
    const object::NOSObjectFile &Obj,
    std::shared_ptr<orc::SymbolStringPool> SSP, Triple TT,
    SubtargetFeatures Features, StringRef FileName,
    LinkGraph::GetEdgeKindNameFunction GetEdgeKindName)
    : Obj(Obj),
      G(std::make_unique<LinkGraph>(FileName.str(), std::move(SSP),
                                    std::move(TT), std::move(Features),
                                    GetEdgeKindName)) {}

NOSLinkGraphBuilder::~NOSLinkGraphBuilder() = default;

Section &NOSLinkGraphBuilder::getOrCreateSection(StringRef Name,
                                                 orc::MemProt Prot) {
  if (Section *Existing = G->findSectionByName(Name))
    return *Existing;
  return G->createSection(Name, Prot);
}

Symbol &NOSLinkGraphBuilder::getOrCreateImageHeaderSymbol() {
  if (!ImageHeaderSym) {
    ImageHeaderSym = &G->addAbsoluteSymbol(
        NOSImageHeaderSymbolName, orc::ExecutorAddr(), /*Size=*/0,
        Linkage::Strong, Scope::Local, /*IsLive=*/true);
  }
  return *ImageHeaderSym;
}

Symbol &NOSLinkGraphBuilder::getOrCreateThreadIndexSymbol() {
  if (!ThreadIndexSym) {
    Section &Sec = getOrCreateSection(NOSThreadIndexSectionName,
                                      orc::MemProt::Read | orc::MemProt::Write);
    Block &B = G->createMutableContentBlock(Sec, /*ContentSize=*/8,
                                            orc::ExecutorAddr(), /*Align=*/8,
                                            /*AlignOffset=*/0,
                                            /*ZeroInitialize=*/true);
    ThreadIndexSym = &G->addDefinedSymbol(B, /*Offset=*/0,
                                          NOSThreadIndexSymbolName, /*Size=*/8,
                                          Linkage::Strong, Scope::Local,
                                          /*IsCallable=*/false, /*IsLive=*/true);
  }
  return *ThreadIndexSym;
}

Expected<std::unique_ptr<LinkGraph>> NOSLinkGraphBuilder::buildGraph() {
  if (Error Err = graphifyChunks())
    return std::move(Err);
  if (Error Err = graphifySymbols())
    return std::move(Err);
  if (Error Err = addRelocations())
    return std::move(Err);
  return std::move(G);
}

Error NOSLinkGraphBuilder::graphifyChunks() {
  const uint64_t NumChunks = Obj.getNumberOfNOSChunks();
  GraphBlocks.assign(static_cast<size_t>(NumChunks), nullptr);
  ChunkBlockOffsets.assign(static_cast<size_t>(NumChunks), 0);

  // Lay out all THREAD_DATA chunks followed by THREAD_ZERO chunks into one
  // contiguous TLS template block so Thread32/Thread64 offsets are exact.
  uint64_t TLSOffset = 0;
  uint64_t MaxTLSAlign = 1;
  bool HasTLS = false;

  for (uint64_t I = 0; I < NumChunks; ++I) {
    const nos_chunk &C = Obj.getNOSChunk(I);
    if (C.kind != NOS_CHUNK_THREAD_DATA)
      continue;
    HasTLS = true;
    MaxTLSAlign = std::max(MaxTLSAlign, C.align);
    TLSOffset = alignTo(TLSOffset, C.align);
    ChunkBlockOffsets[I] = TLSOffset;
    if (C.bytes > UINT64_MAX - TLSOffset)
      return make_error<JITLinkError>("TLS template size overflow in " +
                                      G->getName());
    TLSOffset += C.bytes;
  }

  for (uint64_t I = 0; I < NumChunks; ++I) {
    const nos_chunk &C = Obj.getNOSChunk(I);
    if (C.kind != NOS_CHUNK_THREAD_ZERO)
      continue;
    HasTLS = true;
    MaxTLSAlign = std::max(MaxTLSAlign, C.align);
    TLSOffset = alignTo(TLSOffset, C.align);
    ChunkBlockOffsets[I] = TLSOffset;
    if (C.bytes > UINT64_MAX - TLSOffset)
      return make_error<JITLinkError>("TLS template size overflow in " +
                                      G->getName());
    TLSOffset += C.bytes;
  }

  if (HasTLS) {
    Section &TLSSec =
        getOrCreateSection(NOSThreadDataSectionName, orc::MemProt::Read);
    uint64_t TemplateSize = std::max<uint64_t>(TLSOffset, 1);
    Block &TLSBlock = G->createMutableContentBlock(
        TLSSec, static_cast<size_t>(TemplateSize), orc::ExecutorAddr(),
        MaxTLSAlign, /*AlignOffset=*/0, /*ZeroInitialize=*/true);
    MutableArrayRef<char> TemplateBuf = TLSBlock.getAlreadyMutableContent();

    for (uint64_t I = 0; I < NumChunks; ++I) {
      const nos_chunk &C = Obj.getNOSChunk(I);
      if (C.kind != NOS_CHUNK_THREAD_DATA && C.kind != NOS_CHUNK_THREAD_ZERO)
        continue;
      if (C.kind == NOS_CHUNK_THREAD_DATA && C.bytes > 0) {
        ArrayRef<uint8_t> Data = Obj.getNOSChunkData(I);
        std::memcpy(TemplateBuf.data() + ChunkBlockOffsets[I], Data.data(),
                    Data.size());
      }
      GraphBlocks[I] = &TLSBlock;
    }
    G->addAnonymousSymbol(TLSBlock, 0, TemplateSize, /*IsCallable=*/false,
                          /*IsLive=*/true);
  }

  // Create blocks for all non-TLS chunks.
  for (uint64_t I = 0; I < NumChunks; ++I) {
    const nos_chunk &C = Obj.getNOSChunk(I);
    if (C.kind == NOS_CHUNK_THREAD_DATA || C.kind == NOS_CHUNK_THREAD_ZERO ||
        C.kind == NOS_CHUNK_ATTACHED)
      continue;

    StringRef SecName;
    orc::MemProt Prot = orc::MemProt::Read;
    switch (C.kind) {
    case NOS_CHUNK_CODE:
      SecName = NOSCodeSectionName;
      Prot = orc::MemProt::Read | orc::MemProt::Exec;
      break;
    case NOS_CHUNK_CONSTANT:
      SecName = NOSConstantSectionName;
      Prot = orc::MemProt::Read;
      break;
    case NOS_CHUNK_DATA:
      SecName = NOSDataSectionName;
      Prot = orc::MemProt::Read | orc::MemProt::Write;
      break;
    case NOS_CHUNK_ZERO:
      SecName = NOSZeroSectionName;
      Prot = orc::MemProt::Read | orc::MemProt::Write;
      break;
    case NOS_CHUNK_CONSTRUCTORS:
      SecName = NOSConstructorsSectionName;
      Prot = orc::MemProt::Read;
      break;
    case NOS_CHUNK_UNWIND:
      SecName = NOSUnwindSectionName;
      Prot = orc::MemProt::Read;
      break;
    default:
      return make_error<JITLinkError>("Unknown .NOBJ chunk kind in " +
                                      G->getName());
    }

    Section &Sec = getOrCreateSection(SecName, Prot);
    Block *B = nullptr;
    if (C.kind == NOS_CHUNK_ZERO) {
      B = &G->createZeroFillBlock(Sec, C.bytes, orc::ExecutorAddr(), C.align,
                                  /*AlignOffset=*/0);
    } else {
      ArrayRef<uint8_t> Data = Obj.getNOSChunkData(I);
      ArrayRef<char> Content(reinterpret_cast<const char *>(Data.data()),
                             Data.size());
      B = &G->createContentBlock(Sec, Content, orc::ExecutorAddr(), C.align,
                                 /*AlignOffset=*/0);
    }

    GraphBlocks[I] = B;
    ChunkBlockOffsets[I] = 0;

    if ((C.flags & NOS_CHUNK_KEEP) || C.kind == NOS_CHUNK_CONSTRUCTORS ||
        C.kind == NOS_CHUNK_UNWIND) {
      G->addAnonymousSymbol(*B, 0, C.bytes, /*IsCallable=*/false,
                            /*IsLive=*/true);
    }
  }

  return Error::success();
}

Error NOSLinkGraphBuilder::graphifySymbols() {
  const uint64_t NumSyms = Obj.getNumberOfNOSSymbols();
  GraphSymbols.assign(static_cast<size_t>(NumSyms), nullptr);

  // Deduplicate undefined symbols across translation units in a multi-TU .NOBJ.
  // A symbol is weakly referenced only if every undefined reference to it is
  // NOS_IMPORT_OPTIONAL.
  DenseMap<orc::SymbolStringPtr, bool> ExternalWeakRef;
  DenseMap<orc::SymbolStringPtr, Symbol *> ExternalByName;

  for (uint64_t I = 0; I < NumSyms; ++I) {
    const nos_symbol &Y = Obj.getNOSSymbol(I);
    if (Y.flags & NOS_SYM_DEFINED)
      continue;
    StringRef Name = Obj.getNOSSymbolName(I);
    if (Name.empty())
      return make_error<JITLinkError>("Undefined .NOBJ symbol with empty name");
    bool IsOptional =
        (Y.flags & NOS_SYM_IMPORT) &&
        (Obj.getNOSImport(Y.import_index).flags & NOS_IMPORT_OPTIONAL);
    orc::SymbolStringPtr Interned = G->intern(Name);
    auto [It, Inserted] = ExternalWeakRef.try_emplace(Interned, IsOptional);
    if (!Inserted && !IsOptional)
      It->second = false;
  }

  for (uint64_t I = 0; I < NumSyms; ++I) {
    const nos_symbol &Y = Obj.getNOSSymbol(I);
    StringRef Name = Obj.getNOSSymbolName(I);

    if (Y.flags & NOS_SYM_DEFINED) {
      Block *B = getGraphBlock(Y.chunk);
      if (!B)
        continue; // Defined inside an unmapped ATTACHED chunk.

      uint64_t Offset = getChunkBlockOffset(Y.chunk) + Y.offset;
      Linkage L =
          (Y.flags & NOS_SYM_REPEATABLE) ? Linkage::Weak : Linkage::Strong;
      Scope S = getNOSSymbolScope(Obj, I);
      bool IsCallable = (Y.flags & NOS_SYM_FUNCTION) != 0;
      bool IsLive = (Obj.getNOSChunk(Y.chunk).flags & NOS_CHUNK_KEEP) != 0;

      if (Name.empty()) {
        GraphSymbols[I] =
            &G->addAnonymousSymbol(*B, Offset, Y.size, IsCallable, IsLive);
      } else {
        GraphSymbols[I] = &G->addDefinedSymbol(*B, Offset, Name, Y.size, L, S,
                                               IsCallable, IsLive);
      }
      continue;
    }

    orc::SymbolStringPtr Interned = G->intern(Name);
    auto ExtIt = ExternalByName.find(Interned);
    if (ExtIt != ExternalByName.end()) {
      GraphSymbols[I] = ExtIt->second;
    } else {
      bool IsWeakRef = ExternalWeakRef.lookup(Interned);
      Symbol &ExtSym = G->addExternalSymbol(Interned, Y.size, IsWeakRef);
      ExternalByName[Interned] = &ExtSym;
      GraphSymbols[I] = &ExtSym;
    }
  }

  return Error::success();
}

} // end namespace jitlink
} // end namespace llvm
