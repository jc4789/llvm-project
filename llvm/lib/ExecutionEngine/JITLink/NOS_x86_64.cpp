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

static constexpr char NullImportSlotContent[8] = {0, 0, 0, 0, 0, 0, 0, 0};

// 6-byte indirect jump through a RIP-relative 8-byte import slot:
//   jmp qword ptr [rip + disp32]
static constexpr char ImportStubContent[6] = {
    static_cast<char>(0xFF), 0x25, 0x00, 0x00, 0x00, 0x00};

class NOSImportSlotTableManager
    : public TableManager<NOSImportSlotTableManager> {
public:
  static StringRef getSectionName() { return "$__NOS_BOUND"; }

  explicit NOSImportSlotTableManager(LinkGraph &G) {
    if ((BoundSection = G.findSectionByName(getSectionName())))
      registerExistingEntries();
  }

  bool visitEdge(LinkGraph &G, Block *B, Edge &E) {
    if (E.getKind() != nos_x86_64::RequestImportSlotAndTransformToPCRel32)
      return false;

    LLVM_DEBUG({
      dbgs() << "  Lowering NOS import slot edge at " << B->getFixupAddress(E)
             << " for " << E.getTarget() << "\n";
    });
    E.setKind(x86_64::PCRel32);
    if (E.getTarget().hasName())
      E.setTarget(getEntryForTarget(G, E.getTarget()));
    else
      E.setTarget(createAnonymousImportSlot(G, E.getTarget()));
    return true;
  }

  Symbol &createEntry(LinkGraph &G, Symbol &Target) {
    return createAnonymousImportSlot(G, Target);
  }

private:
  Section &getBoundSection(LinkGraph &G) {
    if (!BoundSection)
      BoundSection = &G.createSection(getSectionName(), orc::MemProt::Read);
    return *BoundSection;
  }

  Symbol &createAnonymousImportSlot(LinkGraph &G, Symbol &Target) {
    auto &B = G.createContentBlock(getBoundSection(G), NullImportSlotContent,
                                   orc::ExecutorAddr(~uint64_t(7)), 8, 0);
    B.addEdge(x86_64::Pointer64, 0, Target, 0);
    return G.addAnonymousSymbol(B, 0, sizeof(NullImportSlotContent),
                                /*IsCallable=*/false, /*IsLive=*/false);
  }

  void registerExistingEntries() {
    for (Symbol *SlotSym : BoundSection->symbols()) {
      Block &B = SlotSym->getBlock();
      if (B.edges_size() != 1)
        continue;
      const Edge &E = *B.edges().begin();
      if (E.getKind() == x86_64::Pointer64 && E.getOffset() == 0 &&
          E.getTarget().hasName())
        registerPreExistingEntry(E.getTarget(), *SlotSym);
    }
  }

  Section *BoundSection = nullptr;
};

class NOSImportStubTableManager
    : public TableManager<NOSImportStubTableManager> {
public:
  static StringRef getSectionName() { return "$__NOS_STUBS"; }

  NOSImportStubTableManager(LinkGraph &G,
                            NOSImportSlotTableManager &ImportSlots)
      : ImportSlots(ImportSlots) {
    if ((StubsSection = G.findSectionByName(getSectionName())))
      registerExistingEntries();
  }

  bool visitEdge(LinkGraph &G, Block *B, Edge &E) {
    if (E.getKind() != x86_64::BranchPCRel32 || E.getTarget().isDefined())
      return false;

    LLVM_DEBUG({
      dbgs() << "  Lowering NOS import stub branch at " << B->getFixupAddress(E)
             << " for " << E.getTarget() << "\n";
    });
    E.setTarget(getEntryForTarget(G, E.getTarget()));
    return true;
  }

  Symbol &createEntry(LinkGraph &G, Symbol &Target) {
    Symbol &SlotSym = ImportSlots.getEntryForTarget(G, Target);
    auto &B = G.createContentBlock(getStubsSection(G), ImportStubContent,
                                   orc::ExecutorAddr(~uint64_t(5)), 1, 0);
    B.addEdge(x86_64::PCRel32, 2, SlotSym, 0);
    return G.addAnonymousSymbol(B, 0, sizeof(ImportStubContent),
                                /*IsCallable=*/true, /*IsLive=*/false);
  }

private:
  Section &getStubsSection(LinkGraph &G) {
    if (!StubsSection)
      StubsSection = &G.createSection(getSectionName(),
                                      orc::MemProt::Read | orc::MemProt::Exec);
    return *StubsSection;
  }

  void registerExistingEntries() {
    for (Symbol *StubSym : StubsSection->symbols()) {
      Block &B = StubSym->getBlock();
      if (B.edges_size() != 1)
        continue;
      const Edge &StubEdge = *B.edges().begin();
      if (StubEdge.getKind() != x86_64::PCRel32 || StubEdge.getOffset() != 2 ||
          !StubEdge.getTarget().isDefined())
        continue;
      Block &SlotBlock = StubEdge.getTarget().getBlock();
      if (SlotBlock.edges_size() != 1)
        continue;
      const Edge &SlotEdge = *SlotBlock.edges().begin();
      if (SlotEdge.getKind() == x86_64::Pointer64 &&
          SlotEdge.getOffset() == 0 && SlotEdge.getTarget().hasName())
        registerPreExistingEntry(SlotEdge.getTarget(), *StubSym);
    }
  }

  NOSImportSlotTableManager &ImportSlots;
  Section *StubsSection = nullptr;
};

Error buildTables_NOS_x86_64(LinkGraph &G) {
  LLVM_DEBUG(dbgs() << "Visiting edges in .NOS graph:\n");

  NOSImportSlotTableManager ImportSlots(G);
  NOSImportStubTableManager ImportStubs(G, ImportSlots);
  visitExistingEdges(G, ImportSlots, ImportStubs);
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

        if (Rel.kind == NOS_RELOC_THREAD_INDEX_RELATIVE32) {
          Symbol &IdxSym = getOrCreateThreadIndexSymbol();
          B->addEdge(x86_64::PCRel32, Offset, IdxSym, Addend);
          continue;
        }
        if (Rel.kind == NOS_RELOC_THREAD_DIRECT32) {
          return make_error<JITLinkError>(
              "NOS_RELOC_THREAD_DIRECT32 is not permitted in JIT code in " +
              G->getName());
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
      return x86_64::applyFixup(G, B, E, nullptr);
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
  }

  if (auto Err = Ctx->modifyPassConfig(*G, Config))
    return Ctx->notifyFailed(std::move(Err));

  NOSJITLinker_x86_64::link(std::move(Ctx), std::move(G), std::move(Config));
}

} // end namespace jitlink
} // end namespace llvm
