//===------ NOSPlatform.cpp - Utilities for executing .NOS in ORC ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/ExecutionEngine/Orc/NOSPlatform.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ExecutionEngine/JITLink/JITLink.h"
#include "llvm/ExecutionEngine/JITLink/NOS.h"
#include "llvm/ExecutionEngine/Orc/ExecutorProcessControl.h"
#include "llvm/ExecutionEngine/Orc/LLJIT.h"
#include "llvm/Support/Endian.h"

#define DEBUG_TYPE "orc"

using namespace llvm;
using namespace llvm::orc;

namespace {

Error platformError(const Twine &What) {
  return make_error<StringError>(What, inconvertibleErrorCode());
}

/// CONSTRUCTORS の表の塊（ブロック）の項の書き換えの相手を、塊の並び（番地の順）と項の順に読む。項は 8 byte の関数の
/// 位置で、どの項も、コードの中の定義を指す書き換えの項を一つ持つ（docs/nos.md の 3.7）。
Error readConstructors(jitlink::LinkGraph &G, std::vector<ExecutorAddr> &Out) {
  jitlink::Section *S =
      G.findSectionByName(jitlink::NOSConstructorsSectionName);
  if (!S)
    return Error::success();
  SmallVector<jitlink::Block *, 8> Blocks(S->blocks().begin(),
                                          S->blocks().end());
  llvm::sort(Blocks, [](const jitlink::Block *A, const jitlink::Block *B) {
    return A->getAddress() < B->getAddress();
  });
  for (jitlink::Block *B : Blocks) {
    SmallVector<const jitlink::Edge *, 8> Entries;
    for (const jitlink::Edge &E : B->edges())
      if (E.getKind() != jitlink::Edge::KeepAlive)
        Entries.push_back(&E);
    llvm::sort(Entries, [](const jitlink::Edge *A, const jitlink::Edge *B) {
      return A->getOffset() < B->getOffset();
    });
    if (Entries.size() * sizeof(uint64_t) != B->getSize())
      return platformError(Twine(G.getName()) +
                           "：構築子の表の項が、関数を指す書き換えの項を一つ"
                           "ずつ持たない");
    for (size_t I = 0; I < Entries.size(); ++I) {
      const jitlink::Edge &E = *Entries[I];
      const jitlink::Symbol &Target = E.getTarget();
      if (E.getOffset() != I * sizeof(uint64_t) || !Target.isDefined() ||
          (Target.getSection().getMemProt() & MemProt::Exec) == MemProt::None)
        return platformError(Twine(G.getName()) + "：構築子の表の項 " +
                             Twine(I) + " が、コードの中の関数を指さない");
      Out.push_back(Target.getAddress() + E.getAddend());
    }
  }
  return Error::success();
}

/// LLJIT の initialize と deinitialize を NOSPlatform へ渡す。
class NOSPlatformSupport : public LLJIT::PlatformSupport {
public:
  explicit NOSPlatformSupport(NOSPlatform &P) : P(P) {}

  Error initialize(JITDylib &JD) override { return P.initialize(JD); }

  /// JIT のコードの破棄子は走らせない（docs/nos.md の 3.7）。
  Error deinitialize(JITDylib &JD) override { return Error::success(); }

private:
  NOSPlatform &P;
};

} // namespace

namespace llvm {
namespace orc {

NOSThreadAreas::~NOSThreadAreas() = default;

/// グラフごとの段と、資源の鍵の知らせを NOSPlatform へ渡す。
class NOSPlatform::Plugin : public ObjectLinkingLayer::Plugin {
public:
  explicit Plugin(NOSPlatform &P) : P(P) {}

  void modifyPassConfig(MaterializationResponsibility &MR,
                        jitlink::LinkGraph &G,
                        jitlink::PassConfiguration &Config) override {
    if (!G.getTargetTriple().isOSBinFormatNOS())
      return;
    Config.PostFixupPasses.push_back(
        [this, &MR](jitlink::LinkGraph &G) { return P.recordGraph(MR, G); });
  }

  Error notifyEmitted(MaterializationResponsibility &MR) override {
    return P.notifyEmitted(MR);
  }
  Error notifyFailed(MaterializationResponsibility &MR) override {
    return P.notifyFailed(MR);
  }
  Error notifyRemovingResources(JITDylib &JD, ResourceKey K) override {
    return P.notifyRemovingResources(JD, K);
  }
  void notifyTransferringResources(JITDylib &JD, ResourceKey DstKey,
                                   ResourceKey SrcKey) override {
    P.notifyTransferringResources(JD, DstKey, SrcKey);
  }

private:
  NOSPlatform &P;
};

NOSPlatform::NOSPlatform(ExecutionSession &ES,
                         std::unique_ptr<NOSThreadAreas> Areas)
    : ES(ES), Areas(std::move(Areas)) {}

Expected<std::unique_ptr<NOSPlatform>>
NOSPlatform::Create(ObjectLinkingLayer &Layer,
                    std::unique_ptr<NOSThreadAreas> Areas) {
  std::unique_ptr<NOSPlatform> P(
      new NOSPlatform(Layer.getExecutionSession(), std::move(Areas)));
  Layer.addPlugin(std::make_shared<Plugin>(*P));
  return std::move(P);
}

Error NOSPlatform::setupJITDylib(JITDylib &JD) { return Error::success(); }

Error NOSPlatform::teardownJITDylib(JITDylib &JD) {
  std::lock_guard<std::mutex> Lock(Mutex);
  Initializers.erase(&JD);
  return Error::success();
}

Error NOSPlatform::notifyAdding(ResourceTracker &RT,
                                const MaterializationUnit &MU) {
  if (!MU.getInitializerSymbol())
    return Error::success();
  std::lock_guard<std::mutex> Lock(Mutex);
  Initializers[&RT.getJITDylib()].push_back(
      {MU.getInitializerSymbol(), RT.getKeyUnsafe(), {}});
  return Error::success();
}

// 記録は、資源の鍵ごとに notifyRemovingResources が外す。
Error NOSPlatform::notifyRemoving(ResourceTracker &RT) {
  return Error::success();
}

Error NOSPlatform::recordGraph(MaterializationResponsibility &MR,
                               jitlink::LinkGraph &G) {
  Emitting E;
  if (Error Err = readConstructors(G, E.Constructors))
    return Err;
  if (!E.Constructors.empty() && !MR.getInitializerSymbol())
    return platformError(Twine(G.getName()) +
                         "：構築子を持つが、初期化のシンボルが無い");

  Expected<std::optional<jitlink::NOSThreadData>> Thread =
      jitlink::getNOSThreadData(G);
  if (!Thread)
    return Thread.takeError();
  if (*Thread) {
    if (!Areas)
      return platformError(Twine(G.getName()) +
                           "：スレッドごとのデータを持つが、実行側のプロセスに"
                           "区画を作る者（NOSThreadAreas）が無い");
    Expected<uint64_t> Index = Areas->create(
        (*Thread)->Initial, (*Thread)->TotalBytes, (*Thread)->Align);
    if (!Index)
      return Index.takeError();
    support::endian::write64le(
        (*Thread)->IndexWord->getAlreadyMutableContent().data(), *Index);
    E.Area = *Index;
  }

  if (E.Constructors.empty() && !E.Area)
    return Error::success();
  std::lock_guard<std::mutex> Lock(Mutex);
  InFlight[&MR] = std::move(E);
  return Error::success();
}

Error NOSPlatform::notifyEmitted(MaterializationResponsibility &MR) {
  Emitting E;
  {
    std::lock_guard<std::mutex> Lock(Mutex);
    auto I = InFlight.find(&MR);
    if (I == InFlight.end())
      return Error::success();
    E = std::move(I->second);
    InFlight.erase(I);
  }
  JITDylib &JD = MR.getTargetJITDylib();
  const SymbolStringPtr &Symbol = MR.getInitializerSymbol();
  bool Recorded = E.Constructors.empty();
  Error Err = MR.withResourceKeyDo([&](ResourceKey K) {
    std::lock_guard<std::mutex> Lock(Mutex);
    if (E.Area)
      AreasByKey[K].push_back(*E.Area);
    auto Dylib = Initializers.find(&JD);
    if (!Symbol || Dylib == Initializers.end())
      return;
    for (Initializer &I : Dylib->second)
      if (I.Symbol == Symbol) {
        I.Key = K;
        I.Constructors = std::move(E.Constructors);
        Recorded = true;
        break;
      }
  });
  if (Err) // 鍵が無く、区画をどこにも記録していない。
    return E.Area ? joinErrors(std::move(Err), Areas->release(*E.Area))
                  : std::move(Err);
  if (!Recorded)
    return platformError(Twine("初期化のシンボル ") + *Symbol +
                         " を足した記録が無い");
  return Error::success();
}

Error NOSPlatform::notifyFailed(MaterializationResponsibility &MR) {
  std::optional<uint64_t> Area;
  {
    std::lock_guard<std::mutex> Lock(Mutex);
    auto I = InFlight.find(&MR);
    if (I == InFlight.end())
      return Error::success();
    Area = I->second.Area;
    InFlight.erase(I);
  }
  return Area ? Areas->release(*Area) : Error::success();
}

Error NOSPlatform::notifyRemovingResources(JITDylib &JD, ResourceKey K) {
  std::vector<uint64_t> Release;
  {
    std::lock_guard<std::mutex> Lock(Mutex);
    auto I = Initializers.find(&JD);
    if (I != Initializers.end())
      llvm::erase_if(I->second,
                     [K](const Initializer &In) { return In.Key == K; });
    auto A = AreasByKey.find(K);
    if (A != AreasByKey.end()) {
      Release = std::move(A->second);
      AreasByKey.erase(A);
    }
  }
  Error Err = Error::success();
  for (uint64_t Index : Release)
    Err = joinErrors(std::move(Err), Areas->release(Index));
  return Err;
}

void NOSPlatform::notifyTransferringResources(JITDylib &JD, ResourceKey DstKey,
                                              ResourceKey SrcKey) {
  std::lock_guard<std::mutex> Lock(Mutex);
  auto I = Initializers.find(&JD);
  if (I != Initializers.end())
    for (Initializer &In : I->second)
      if (In.Key == SrcKey)
        In.Key = DstKey;
  auto A = AreasByKey.find(SrcKey);
  if (A != AreasByKey.end()) {
    std::vector<uint64_t> Moved = std::move(A->second);
    AreasByKey.erase(A);
    llvm::append_range(AreasByKey[DstKey], Moved);
  }
}

Error NOSPlatform::initialize(JITDylib &JD) {
  Expected<std::vector<JITDylibSP>> Order = JD.getDFSLinkOrder();
  if (!Order)
    return Order.takeError();

  auto &EPC = ES.getExecutorProcessControl();
  for (const JITDylibSP &Dylib : llvm::reverse(*Order)) {
    // 初期化のシンボルを作らせる。作り終えた MU の構築子は notifyEmitted が記録している。
    SymbolLookupSet Symbols;
    {
      std::lock_guard<std::mutex> Lock(Mutex);
      auto I = Initializers.find(Dylib.get());
      if (I == Initializers.end())
        continue;
      for (const Initializer &In : I->second)
        Symbols.add(In.Symbol, SymbolLookupFlags::WeaklyReferencedSymbol);
    }
    if (Expected<SymbolMap> Done = ES.lookup(
            makeJITDylibSearchOrder(Dylib.get(),
                                    JITDylibLookupFlags::MatchAllSymbols),
            std::move(Symbols));
        !Done)
      return Done.takeError();

    std::vector<Initializer> Run;
    {
      std::lock_guard<std::mutex> Lock(Mutex);
      auto I = Initializers.find(Dylib.get());
      if (I == Initializers.end())
        continue;
      Run = std::move(I->second);
      Initializers.erase(I);
    }
    for (const Initializer &In : Run)
      for (ExecutorAddr Constructor : In.Constructors)
        if (Expected<int32_t> R = EPC.runAsVoidFunction(Constructor); !R)
          return R.takeError();
  }
  return Error::success();
}

Expected<JITDylibSP> setUpNOSPlatform(LLJIT &J,
                                      std::unique_ptr<NOSThreadAreas> Areas) {
  auto *Layer = dyn_cast<ObjectLinkingLayer>(&J.getObjLinkingLayer());
  if (!Layer)
    return platformError(
        "NOSPlatform は JITLink の層（ObjectLinkingLayer）の上で動く");
  Expected<std::unique_ptr<NOSPlatform>> P =
      NOSPlatform::Create(*Layer, std::move(Areas));
  if (!P)
    return P.takeError();
  NOSPlatform &Platform = **P;
  J.getExecutionSession().setPlatform(std::move(*P));
  J.setPlatformSupport(std::make_unique<NOSPlatformSupport>(Platform));
  return nullptr;
}

} // end namespace orc
} // end namespace llvm
