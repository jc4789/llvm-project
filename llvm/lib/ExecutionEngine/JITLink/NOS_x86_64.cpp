//===---- NOS_x86_64.cpp - JIT linker implementation for .NOS/x86-64 ------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/ExecutionEngine/JITLink/NOS_x86_64.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/ExecutionEngine/JITLink/JITLink.h"
#include "llvm/ExecutionEngine/JITLink/NOS.h"
#include "llvm/ExecutionEngine/JITLink/TableManager.h"
#include "llvm/ExecutionEngine/JITLink/x86_64.h"
#include "llvm/Object/NOS.h"
#include "llvm/Support/Debug.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/MathExtras.h"

#include "DefineExternalSectionStartAndEndSymbols.h"
#include "JITLinkGeneric.h"
#include "NOSLinkGraphBuilder.h"

#define DEBUG_TYPE "jitlink"

using namespace llvm;
using namespace llvm::jitlink;

namespace {

class NOSImportSlotVisitor {
public:
  NOSImportSlotVisitor(x86_64::GOTTableManager &GOT) : GOT(GOT) {}

  bool visitEdge(LinkGraph &G, Block *B, Edge &E) {
    if (E.getKind() != nos_x86_64::RequestImportSlotAndTransformToPCRel32)
      return false;

    LLVM_DEBUG({
      dbgs() << "  Lowering NOS import slot edge at " << B->getFixupAddress(E)
             << " for " << E.getTarget() << "\n";
    });
    E.setKind(x86_64::PCRel32);
    if (E.getTarget().hasName()) {
      E.setTarget(GOT.getEntryForTarget(G, E.getTarget()));
    } else {
      Section *GOTSec = G.findSectionByName(x86_64::GOTTableManager::getSectionName());
      if (!GOTSec)
        GOTSec = &G.createSection(x86_64::GOTTableManager::getSectionName(),
                                  orc::MemProt::Read);
      E.setTarget(x86_64::createAnonymousPointer(G, *GOTSec, &E.getTarget()));
    }
    return true;
  }

private:
  x86_64::GOTTableManager &GOT;
};

Error buildTables_NOS_x86_64(LinkGraph &G) {
  LLVM_DEBUG(dbgs() << "Visiting edges in .NOS graph:\n");

  x86_64::GOTTableManager GOT(G);
  x86_64::PLTTableManager PLT(G, GOT);
  NOSImportSlotVisitor ImportSlots(GOT);
  visitExistingEdges(G, GOT, PLT, ImportSlots);
  return Error::success();
}

} // namespace

namespace llvm {
namespace jitlink {

namespace nos_x86_64 {

const char *getEdgeKindName(Edge::Kind K) {
  switch (K) {
  case Image64:
    return "NOS_Image64";
  case Thread32:
    return "NOS_Thread32";
  case Thread64:
    return "NOS_Thread64";
  case RequestImportSlotAndTransformToPCRel32:
    return "NOS_RequestImportSlotAndTransformToPCRel32";
  default:
    return x86_64::getEdgeKindName(K);
  }
}

} // end namespace nos_x86_64

class NOSLinkGraphBuilder_x86_64 : public NOSLinkGraphBuilder {
public:
  NOSLinkGraphBuilder_x86_64(const object::NOSObjectFile &Obj,
                             std::shared_ptr<orc::SymbolStringPool> SSP,
                             Triple TT, SubtargetFeatures Features,
                             StringRef FileName)
      : NOSLinkGraphBuilder(Obj, std::move(SSP), std::move(TT),
                            std::move(Features), FileName,
                            nos_x86_64::getEdgeKindName) {}

private:
  Error addRelocations() override {
    LLVM_DEBUG(dbgs() << "Processing .NOBJ x86-64 relocations:\n");

    for (uint64_t ChunkIdx = 0; ChunkIdx < Obj.getNumberOfNOSChunks();
         ++ChunkIdx) {
      Block *B = getGraphBlock(ChunkIdx);
      if (!B)
        continue;

      const nos_chunk &Chunk = Obj.getNOSChunk(ChunkIdx);
      uint64_t BaseOff = getChunkBlockOffset(ChunkIdx);

      for (const nos_relocation &Rel : Obj.getNOSChunkRelocations(ChunkIdx)) {
        Edge::OffsetT Offset = BaseOff + Rel.offset;
        Edge::AddendT Addend = static_cast<int64_t>(Rel.addend);

        if (Rel.kind == NOS_RELOC_HEADER64) {
          Symbol &HdrSym = getOrCreateImageHeaderSymbol();
          B->addEdge(x86_64::Pointer64, Offset, HdrSym, Addend);
          continue;
        }
        if (Rel.kind == NOS_RELOC_THREAD_INDEX_RELATIVE32) {
          Symbol &IdxSym = getOrCreateThreadIndexSymbol();
          B->addEdge(x86_64::PCRel32, Offset, IdxSym, Addend);
          continue;
        }

        Symbol *Target = getGraphSymbol(Rel.symbol);
        if (!Target)
          return make_error<JITLinkError>(
              "Relocation references unavailable symbol in " + G->getName());

        Edge::Kind Kind = Edge::Invalid;
        switch (Rel.kind) {
        case NOS_RELOC_ABSOLUTE64:
          Kind = x86_64::Pointer64;
          break;
        case NOS_RELOC_RELATIVE32: {
          const nos_symbol &Sym = Obj.getNOSSymbol(Rel.symbol);
          if ((Sym.flags & NOS_SYM_FUNCTION) && Chunk.kind == NOS_CHUNK_CODE &&
              Addend == 0)
            Kind = x86_64::BranchPCRel32;
          else
            Kind = x86_64::PCRel32;
          break;
        }
        case NOS_RELOC_RELATIVE64:
          Kind = x86_64::Delta64;
          break;
        case NOS_RELOC_IMAGE64:
          (void)getOrCreateImageHeaderSymbol();
          Kind = nos_x86_64::Image64;
          break;
        case NOS_RELOC_THREAD32:
          Kind = nos_x86_64::Thread32;
          break;
        case NOS_RELOC_THREAD64:
          Kind = nos_x86_64::Thread64;
          break;
        case NOS_RELOC_IMPORT_RELATIVE32:
          Kind = nos_x86_64::RequestImportSlotAndTransformToPCRel32;
          break;
        default:
          return make_error<JITLinkError>(
              "Unsupported .NOBJ x86-64 relocation kind " +
              object::getNOSRelocationTypeName(Rel.kind) + " in " +
              G->getName());
        }

        Edge GE(Kind, Offset, *Target, Addend);
        LLVM_DEBUG({
          dbgs() << "    ";
          printEdge(dbgs(), *B, GE, nos_x86_64::getEdgeKindName(Kind));
          dbgs() << "\n";
        });
        B->addEdge(std::move(GE));
      }
    }

    return Error::success();
  }
};

class NOSJITLinker_x86_64 : public JITLinker<NOSJITLinker_x86_64> {
  friend class JITLinker<NOSJITLinker_x86_64>;

public:
  NOSJITLinker_x86_64(std::unique_ptr<JITLinkContext> Ctx,
                      std::unique_ptr<LinkGraph> G,
                      PassConfiguration PassConfig)
      : JITLinker(std::move(Ctx), std::move(G), std::move(PassConfig)) {
    getPassConfig().PostAllocationPasses.push_back(
        [this](LinkGraph &LG) { return resolveNOSBases(LG); });
  }

private:
  orc::ExecutorAddr ImageBase;
  orc::ExecutorAddr TLSBase;

  Error resolveNOSBases(LinkGraph &G) {
    bool HasMin = false;
    orc::ExecutorAddr MinAddr;
    for (Block *B : G.blocks()) {
      if (!HasMin || B->getAddress() < MinAddr) {
        MinAddr = B->getAddress();
        HasMin = true;
      }
    }
    ImageBase = HasMin ? MinAddr : orc::ExecutorAddr();

    if (Symbol *HdrSym = G.findAbsoluteSymbolByName(
            G.intern(NOSImageHeaderSymbolName))) {
      HdrSym->getAddressable().setAddress(ImageBase);
    }

    if (Section *TLSSec = G.findSectionByName(NOSThreadDataSectionName)) {
      if (!TLSSec->empty())
        TLSBase = SectionRange(*TLSSec).getStart();
    }

    return Error::success();
  }

  Error applyFixup(LinkGraph &G, Block &B, const Edge &E) const {
    char *BlockWorkingMem = B.getAlreadyMutableContent().data();
    char *FixupPtr = BlockWorkingMem + E.getOffset();

    switch (E.getKind()) {
    case nos_x86_64::Image64: {
      uint64_t Value = static_cast<uint64_t>(
          (E.getTarget().getAddress() - ImageBase) + E.getAddend());
      support::endian::write64le(FixupPtr, Value);
      return Error::success();
    }
    case nos_x86_64::Thread32: {
      int64_t Value = (E.getTarget().getAddress() - TLSBase) + E.getAddend();
      if (!isInt<32>(Value) && !isUInt<32>(static_cast<uint64_t>(Value)))
        return makeTargetOutOfRangeError(G, B, E);
      support::endian::write32le(FixupPtr, static_cast<uint32_t>(Value));
      return Error::success();
    }
    case nos_x86_64::Thread64: {
      uint64_t Value = static_cast<uint64_t>(
          (E.getTarget().getAddress() - TLSBase) + E.getAddend());
      support::endian::write64le(FixupPtr, Value);
      return Error::success();
    }
    default:
      return x86_64::applyFixup(G, B, E, /*GOTSymbol=*/nullptr);
    }
  }
};

Expected<std::unique_ptr<LinkGraph>> createLinkGraphFromNOSObject_x86_64(
    MemoryBufferRef ObjectBuffer, std::shared_ptr<orc::SymbolStringPool> SSP) {
  LLVM_DEBUG({
    dbgs() << "Building .NOS LinkGraph for "
           << ObjectBuffer.getBufferIdentifier() << "...\n";
  });

  auto NOSObj = object::NOSObjectFile::create(ObjectBuffer);
  if (!NOSObj)
    return NOSObj.takeError();

  auto Features = (*NOSObj)->getFeatures();
  if (!Features)
    return Features.takeError();

  return NOSLinkGraphBuilder_x86_64(**NOSObj, std::move(SSP),
                                    (*NOSObj)->makeTriple(),
                                    std::move(*Features),
                                    (*NOSObj)->getFileName())
      .buildGraph();
}

void link_NOS_x86_64(std::unique_ptr<LinkGraph> G,
                     std::unique_ptr<JITLinkContext> Ctx) {
  PassConfiguration Config;

  if (Ctx->shouldAddDefaultTargetPasses(G->getTargetTriple())) {
    if (auto MarkLive = Ctx->getMarkLivePass(G->getTargetTriple()))
      Config.PrePrunePasses.push_back(std::move(MarkLive));
    else
      Config.PrePrunePasses.push_back(markAllSymbolsLive);

    Config.PostPrunePasses.push_back(buildTables_NOS_x86_64);

    Config.PostAllocationPasses.push_back(
        createDefineExternalSectionStartAndEndSymbolsPass(
            identifyNOSSectionStartAndEndSymbols));

    Config.PreFixupPasses.push_back(x86_64::optimizeGOTAndStubAccesses);
  }

  if (auto Err = Ctx->modifyPassConfig(*G, Config))
    return Ctx->notifyFailed(std::move(Err));

  NOSJITLinker_x86_64::link(std::move(Ctx), std::move(G), std::move(Config));
}

} // end namespace jitlink
} // end namespace llvm
