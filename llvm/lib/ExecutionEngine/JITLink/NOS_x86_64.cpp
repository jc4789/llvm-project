//===---- NOS_x86_64.cpp - JIT linker implementation for .NOS/x86-64 ------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS の x86-64 のリロケーション（llvm/BinaryFormat/nos.h の
// enum nos_x86_64_relocation）を x86_64 の辺にする。スロット（G）はグラフの
// GOT の項目で、インポートへの call と jmp のサンクは PLT のスタブ。TLS の
// ディスクリプターはグラフのブロックで、実行側のプラグイン
// （orc::NOSThreadLocalPlugin）が fixup の後に埋める。
//
//===----------------------------------------------------------------------===//

#include "llvm/ExecutionEngine/JITLink/NOS_x86_64.h"

#include "DefineExternalSectionStartAndEndSymbols.h"
#include "EHFrameSupportImpl.h"
#include "JITLinkGeneric.h"
#include "NOSLinkGraphBuilder.h"

#include "llvm/ExecutionEngine/JITLink/DWARFRecordSectionSplitter.h"
#include "llvm/ExecutionEngine/JITLink/TableManager.h"
#include "llvm/ExecutionEngine/JITLink/x86_64.h"
#include "llvm/Object/NOS.h"
#include "llvm/Support/Endian.h"

#define DEBUG_TYPE "jitlink"

using namespace llvm;
using namespace llvm::jitlink;

namespace {

class NOSJITLinker_x86_64 : public JITLinker<NOSJITLinker_x86_64> {
  friend class JITLinker<NOSJITLinker_x86_64>;

public:
  NOSJITLinker_x86_64(std::unique_ptr<JITLinkContext> Ctx,
                      std::unique_ptr<LinkGraph> G,
                      PassConfiguration PassConfig)
      : JITLinker(std::move(Ctx), std::move(G), std::move(PassConfig)) {}

private:
  Error applyFixup(LinkGraph &G, Block &B, const Edge &E) const {
    return x86_64::applyFixup(G, B, E, nullptr);
  }
};

class NOSLinkGraphBuilder_x86_64 : public NOSLinkGraphBuilder {
public:
  NOSLinkGraphBuilder_x86_64(const object::NOSObjectFile &Obj,
                             std::shared_ptr<orc::SymbolStringPool> SSP,
                             Triple TT, SubtargetFeatures Features)
      : NOSLinkGraphBuilder(Obj, std::move(SSP), std::move(TT),
                            std::move(Features), x86_64::getEdgeKindName) {}

private:
  struct EdgeInfo {
    Edge::Kind Kind;
    Symbol *Target;
    int64_t Addend;
  };

  Expected<EdgeInfo> mapRelocation(const nos_relocation &R,
                                   uint32_t SectionIndex, const Block &B,
                                   uint64_t Offset, Symbol &Target);

  Error addRelocation(const nos_relocation &R, uint32_t SectionIndex, Block &B,
                      uint64_t Offset, Symbol &Target) override {
    // ディスクリプターの呼び出し call [rax] は印で、値を書かない。
    if (R.kind == NOS_X86_64_TLS_CALL)
      return Error::success();
    Expected<EdgeInfo> E = mapRelocation(R, SectionIndex, B, Offset, Target);
    if (!E)
      return E.takeError();
    B.addEdge(E->Kind, Offset, *E->Target, E->Addend);
    return Error::success();
  }

  StringRef getRelocationName(uint32_t Kind) const override {
    return object::nosX86_64RelocationName(Kind);
  }
};

} // end anonymous namespace

// x86_64 の辺の式は、PC 相対の 32 bit の場所が命令の最後にあるもの
// （BranchPCRel32 と、GOT の読み込みの PCRel32GOTLoadREXRelaxable）では
// S + A − (P + 4)、ほかは nos.h の式と同じ。前者は addend に 4 を足して
// nos.h の S + A − P に合わせる。
Expected<NOSLinkGraphBuilder_x86_64::EdgeInfo>
NOSLinkGraphBuilder_x86_64::mapRelocation(const nos_relocation &R,
                                          uint32_t SectionIndex,
                                          const Block &B, uint64_t Offset,
                                          Symbol &Target) {
  switch (static_cast<nos_x86_64_relocation>(R.kind)) {
  case NOS_X86_64_ABS64:
    return EdgeInfo{x86_64::Pointer64, &Target, R.addend};
  case NOS_X86_64_ABS32:
  case NOS_X86_64_ABS32S:
    // JIT のコードはどこにでも置かれるので、このグラフの中のシンボルは指せない。
    // 外のシンボルは、引いた値が 32 bit に入るかを辺が確かめる。
    if (Target.isDefined())
      return relocationError(R, SectionIndex, "絶対シンボルだけを指せる");
    return EdgeInfo{R.kind == NOS_X86_64_ABS32 ? x86_64::Pointer32
                                               : x86_64::Pointer32Signed,
                    &Target, R.addend};
  case NOS_X86_64_PC32:
    return EdgeInfo{x86_64::Delta32, &Target, R.addend};
  case NOS_X86_64_PC64:
    return EdgeInfo{x86_64::Delta64, &Target, R.addend};
  case NOS_X86_64_BRANCH32:
    return EdgeInfo{x86_64::BranchPCRel32, &Target, R.addend + 4};
  case NOS_X86_64_SLOT32:
    return EdgeInfo{x86_64::RequestGOTAndTransformToDelta32, &Target,
                    R.addend};
  case NOS_X86_64_SLOT32_LOAD: {
    // 届く先なら、x86_64::optimizeGOTAndStubAccesses が mov を lea にする。
    // 命令は REX か REX2 の前置きの付いた mov r64, [rip + x]。
    ArrayRef<char> C = B.getContent();
    if (Offset < 3 || uint8_t(C[Offset - 2]) != 0x8b ||
        (uint8_t(C[Offset - 1]) & 0xc7) != 0x05)
      return relocationError(R, SectionIndex,
                             "命令が mov r64, [rip + x] でない");
    return EdgeInfo{x86_64::RequestGOTAndTransformToPCRel32GOTLoadREXRelaxable,
                    &Target, R.addend + 4};
  }
  case NOS_X86_64_SLOT32_BRANCH: {
    // 届く先なら、x86_64::optimizeGOTAndStubAccesses が直接の call か jmp に
    // する。命令は call [rip + x]（ff 15）か jmp [rip + x]（ff 25）。
    ArrayRef<char> C = B.getContent();
    if (Offset < 2 || uint8_t(C[Offset - 2]) != 0xff ||
        (uint8_t(C[Offset - 1]) != 0x15 && uint8_t(C[Offset - 1]) != 0x25))
      return relocationError(R, SectionIndex,
                             "命令が call [rip + x] か jmp [rip + x] でない");
    return EdgeInfo{x86_64::RequestGOTAndTransformToPCRel32GOTLoadRelaxable,
                    &Target, R.addend + 4};
  }
  case NOS_X86_64_TP32:
  case NOS_X86_64_TP_SLOT32:
    return relocationError(
        R, SectionIndex,
        "プログラムだけのリロケーション（JIT のコードの TLS ブロックは、" +
            Twine("スレッドポインターからの固定オフセットにない）"));
  case NOS_X86_64_TLS_DESCRIPTOR32: {
    // lea rax, [rip + D]：D + A − P。
    Expected<Symbol &> Descriptor = getTLSDescriptor(R, SectionIndex);
    if (!Descriptor)
      return Descriptor.takeError();
    return EdgeInfo{x86_64::Delta32, &*Descriptor, R.addend};
  }
  case NOS_X86_64_TLS_CALL:
    llvm_unreachable("addRelocation が辺を作らない");
  case NOS_X86_64_TLS_OFFSET32:
  case NOS_X86_64_TLS_OFFSET64: {
    Expected<Symbol &> Offset = getTLSOffsetSymbol(R, SectionIndex);
    if (!Offset)
      return Offset.takeError();
    return EdgeInfo{R.kind == NOS_X86_64_TLS_OFFSET32 ? x86_64::Pointer32Signed
                                                      : x86_64::Pointer64,
                    &*Offset, R.addend};
  }
  case NOS_X86_64_SECTION32:
  case NOS_X86_64_SECTION64: {
    if (getObject().getNOSSection(SectionIndex).role != NOS_ROLE_DEBUG)
      return relocationError(R, SectionIndex,
                             "DWARF の部分の間の参照だけに使える");
    Expected<int64_t> Bias = getDwarfPartBias(R, SectionIndex);
    if (!Bias)
      return Bias.takeError();
    return EdgeInfo{R.kind == NOS_X86_64_SECTION32 ? x86_64::Pointer32
                                                   : x86_64::Pointer64,
                    &Target, R.addend + *Bias};
  }
  }
  llvm_unreachable("読み込みが拒否したリロケーション");
}

// TLS のディスクリプターの 1 語目（解決の関数の番地）は、実行側のプラグインが
// fixup の後に書く。書かれないまま走ると番地 0 を呼ぶので、リンクを失敗させる。
static Error checkTLSDescriptors_NOS_x86_64(LinkGraph &G) {
  Section *DS = G.findSectionByName(NOSTLSDescriptorSectionName);
  if (!DS)
    return Error::success();
  for (Block *B : DS->blocks())
    if (!support::endian::read64le(B->getContent().data()))
      return make_error<JITLinkError>(
          G.getName() + "：TLS のディスクリプターを埋める実行側のプラグイン" +
          "（orc::NOSThreadLocalPlugin）が無い");
  return Error::success();
}

static Error buildTables_NOS_x86_64(LinkGraph &G) {
  x86_64::GOTTableManager GOT(G);
  x86_64::PLTTableManager PLT(G, GOT);
  visitExistingEdges(G, GOT, PLT);
  return Error::success();
}

Expected<std::unique_ptr<LinkGraph>> jitlink::createLinkGraphFromNOSObject_x86_64(
    MemoryBufferRef ObjectBuffer, std::shared_ptr<orc::SymbolStringPool> SSP) {
  Expected<std::unique_ptr<object::NOSObjectFile>> Obj =
      object::NOSObjectFile::create(ObjectBuffer);
  if (!Obj)
    return Obj.takeError();
  Expected<SubtargetFeatures> Features = (*Obj)->getFeatures();
  if (!Features)
    return Features.takeError();
  return NOSLinkGraphBuilder_x86_64(**Obj, std::move(SSP), (*Obj)->makeTriple(),
                                    std::move(*Features))
      .buildGraph();
}

void jitlink::link_NOS_x86_64(std::unique_ptr<LinkGraph> G,
                              std::unique_ptr<JITLinkContext> Ctx) {
  PassConfiguration Config;

  if (Ctx->shouldAddDefaultTargetPasses(G->getTargetTriple())) {
    Config.PrePrunePasses.push_back(
        DWARFRecordSectionSplitter(NOSUnwindSectionName));
    Config.PrePrunePasses.push_back(EHFrameEdgeFixer(
        NOSUnwindSectionName, x86_64::PointerSize, x86_64::Pointer32,
        x86_64::Pointer64, x86_64::Delta32, x86_64::Delta64,
        x86_64::NegDelta32));
    Config.PrePrunePasses.push_back(EHFrameNullTerminator(NOSUnwindSectionName));

    if (auto MarkLive = Ctx->getMarkLivePass(G->getTargetTriple()))
      Config.PrePrunePasses.push_back(std::move(MarkLive));
    else
      Config.PrePrunePasses.push_back(markAllSymbolsLive);

    // スロットと、インポートへの call と jmp のスタブ。
    Config.PostPrunePasses.push_back(buildTables_NOS_x86_64);

    Config.PostAllocationPasses.push_back(
        createDefineExternalSectionStartAndEndSymbolsPass(
            identifyNOSSectionStartAndEndSymbols));

    Config.PreFixupPasses.push_back(x86_64::optimizeGOTAndStubAccesses);
  }

  if (auto Err = Ctx->modifyPassConfig(*G, Config))
    return Ctx->notifyFailed(std::move(Err));
  // プラグインの段（modifyPassConfig が足した）の後に確かめる。
  Config.PostFixupPasses.push_back(checkTLSDescriptors_NOS_x86_64);

  NOSJITLinker_x86_64::link(std::move(Ctx), std::move(G), std::move(Config));
}
