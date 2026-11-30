//===------ NOSPlatform.cpp - Utilities for executing .NOS in Orc ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/ExecutionEngine/Orc/NOSPlatform.h"

#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ExecutionEngine/JITLink/NOS.h"
#include "llvm/ExecutionEngine/JITLink/x86_64.h"
#include "llvm/ExecutionEngine/Orc/ExecutorProcessControl.h"
#include "llvm/Support/Endian.h"
#include <functional>

#if defined(__nocturne__)
#include <algorithm>
#include <nocturne/core/thread.h>
#include <string>

// TLS のディスクリプターの解決の関数（中核のライブラリーの予約の名前。契約 nocturne.c）。番地だけを使う。
extern "C" void __nos_tls_resolve();

// 結果コードの文。
static std::string nocturneResultText(n_result R) {
  char Text[128];
  n_result Length = n_result_text(R, Text, sizeof Text);
  return Length < 0 ? std::string()
                    : std::string(Text, std::min<size_t>(Length, sizeof Text));
}
#endif

#define DEBUG_TYPE "orc"

using namespace llvm;
using namespace llvm::orc;

namespace {

constexpr StringRef FinalizeSectionName = "__nos_finalize";

// __cxa_finalize(&__dso_handle) を、実行側に __cxa_finalize がある時だけ呼ぶ。
// 最初の引数は rax（Nocturne の docs/nocturne-native-abi.md の §0）。
//     mov rcx, [rip + スロット]      ; スロット = __cxa_finalize（弱い参照）
//     test rcx, rcx
//     jz 1f
//     lea rax, [rip + __dso_handle]
//     jmp rcx
//  1: ret
constexpr char FinalizeCode[] = {
    0x48,       char(0x8b), 0x0d,       0, 0, 0, 0, //
    0x48,       char(0x85), char(0xc9),             //
    0x74,       0x09,                               //
    0x48,       char(0x8d), 0x05,       0, 0, 0, 0, //
    char(0xff), char(0xe1),                         //
    char(0xc3)};
constexpr uint32_t FinalizeSlotFixup = 3;
constexpr uint32_t FinalizeHandleFixup = 15;
constexpr char ZeroPointer[8] = {};

} // end anonymous namespace

/// JITDylib の __dso_handle（void *__dso_handle = &__dso_handle）と、それで
/// __cxa_finalize を呼ぶ関数。JIT のコードが __dso_handle を参照した時に実体化
/// する。
class NOSPlatform::DSOHandleMaterializationUnit : public MaterializationUnit {
public:
  DSOHandleMaterializationUnit(NOSPlatform &P)
      : MaterializationUnit(createInterface(P)), P(P) {}

  StringRef getName() const override { return "NOSDSOHandleMU"; }

  void materialize(std::unique_ptr<MaterializationResponsibility> R) override {
    using namespace jitlink;
    auto G = std::make_unique<LinkGraph>(
        "<NOSPlatform __dso_handle>", P.ES.getSymbolStringPool(),
        P.ES.getTargetTriple(), SubtargetFeatures(), x86_64::getEdgeKindName);

    Section &Data = G->createSection("__dso_handle", MemProt::Read);
    Block &HandleBlock =
        G->createContentBlock(Data, ZeroPointer, ExecutorAddr(), 8, 0);
    Symbol &Handle =
        G->addDefinedSymbol(HandleBlock, 0, P.DSOHandleSymbol, 8,
                            Linkage::Strong, Scope::Default, false, true);
    HandleBlock.addEdge(x86_64::Pointer64, 0, Handle, 0);

    Block &SlotBlock =
        G->createContentBlock(Data, ZeroPointer, ExecutorAddr(), 8, 0);
    Symbol &Slot = G->addAnonymousSymbol(SlotBlock, 0, 8, false, false);
    SlotBlock.addEdge(x86_64::Pointer64, 0,
                      G->addExternalSymbol("__cxa_finalize", 0, true), 0);

    Section &Code = G->createSection(FinalizeSectionName,
                                     MemProt::Read | MemProt::Exec);
    Block &CodeBlock =
        G->createContentBlock(Code, FinalizeCode, ExecutorAddr(), 16, 0);
    G->addAnonymousSymbol(CodeBlock, 0, sizeof FinalizeCode, true, true);
    CodeBlock.addEdge(x86_64::Delta32, FinalizeSlotFixup, Slot, -4);
    CodeBlock.addEdge(x86_64::Delta32, FinalizeHandleFixup, Handle, -4);

    {
      std::lock_guard<std::mutex> Lock(P.PlatformMutex);
      P.DSOHandleResponsibilities.insert({R.get(), ExecutorAddr()});
    }
    P.ObjLinkingLayer.emit(std::move(R), std::move(G));
  }

  void discard(const JITDylib &JD, const SymbolStringPtr &Sym) override {}

private:
  static Interface createInterface(NOSPlatform &P) {
    SymbolFlagsMap Flags;
    Flags[P.DSOHandleSymbol] = JITSymbolFlags::Exported;
    return Interface(std::move(Flags), nullptr);
  }

  NOSPlatform &P;
};

/// リンクしたオブジェクトの INIT と FINI の関数と、__dso_handle のグラフの
/// __cxa_finalize を呼ぶ関数を記録する。
class NOSPlatform::NOSPlatformPlugin : public ObjectLinkingLayer::Plugin {
public:
  NOSPlatformPlugin(NOSPlatform &P) : P(P) {}

  void modifyPassConfig(MaterializationResponsibility &MR,
                        jitlink::LinkGraph &G,
                        jitlink::PassConfiguration &Config) override {
    bool IsDSOHandle;
    {
      std::lock_guard<std::mutex> Lock(P.PlatformMutex);
      IsDSOHandle = P.DSOHandleResponsibilities.count(&MR);
    }
    if (IsDSOHandle) {
      Config.PostAllocationPasses.push_back(
          [this, &MR](jitlink::LinkGraph &G) -> Error {
            jitlink::Section *Code = G.findSectionByName(FinalizeSectionName);
            std::lock_guard<std::mutex> Lock(P.PlatformMutex);
            P.DSOHandleResponsibilities[&MR] =
                (*Code->blocks().begin())->getAddress();
            return Error::success();
          });
      return;
    }
    if (any_of(G.sections(), [](jitlink::Section &S) {
          return jitlink::getNOSStructorSection(S.getName()).has_value();
        }))
      Config.PostFixupPasses.push_back(
          [this, &MR](jitlink::LinkGraph &G) { return recordStructors(MR, G); });
  }

  Error notifyEmitted(MaterializationResponsibility &MR) override {
    std::vector<Structor> Structors;
    ExecutorAddr Finalize;
    {
      std::lock_guard<std::mutex> Lock(P.PlatformMutex);
      if (auto I = P.InFlight.find(&MR); I != P.InFlight.end()) {
        Structors = std::move(I->second);
        P.InFlight.erase(I);
      }
      if (auto I = P.DSOHandleResponsibilities.find(&MR);
          I != P.DSOHandleResponsibilities.end()) {
        Finalize = I->second;
        P.DSOHandleResponsibilities.erase(I);
      }
      // INIT と FINI のセクションが全部グループごと外れたオブジェクトの分。
      if (auto I = P.States.find(&MR.getTargetJITDylib()); I != P.States.end())
        I->second.AddOrder.erase(MR.getInitializerSymbol());
    }
    if (Structors.empty() && !Finalize)
      return Error::success();
    return MR.withResourceKeyDo([&](ResourceKey K) {
      std::lock_guard<std::mutex> Lock(P.PlatformMutex);
      JITDylibState &State = P.States[&MR.getTargetJITDylib()];
      for (Structor &S : Structors) {
        S.Key = K;
        State.Pending.push_back(S);
      }
      if (Finalize) {
        State.Finalize = Finalize;
        State.FinalizeKey = K;
      }
    });
  }

  Error notifyFailed(MaterializationResponsibility &MR) override {
    std::lock_guard<std::mutex> Lock(P.PlatformMutex);
    P.InFlight.erase(&MR);
    P.DSOHandleResponsibilities.erase(&MR);
    auto I = P.States.find(&MR.getTargetJITDylib());
    if (I != P.States.end())
      I->second.AddOrder.erase(MR.getInitializerSymbol());
    return Error::success();
  }

  // 消すオブジェクトの INIT、FINI、__cxa_finalize は、走らせずに忘れる
  // （走らせるのは initialize と deinitialize だけ）。
  Error notifyRemovingResources(JITDylib &JD, ResourceKey K) override {
    std::lock_guard<std::mutex> Lock(P.PlatformMutex);
    auto I = P.States.find(&JD);
    if (I == P.States.end())
      return Error::success();
    JITDylibState &State = I->second;
    auto Removed = [K](const Structor &S) { return S.Key == K; };
    erase_if(State.Pending, Removed);
    erase_if(State.Finis, Removed);
    if (State.Finalize && State.FinalizeKey == K)
      State.Finalize = ExecutorAddr();
    return Error::success();
  }

  void notifyTransferringResources(JITDylib &JD, ResourceKey DstKey,
                                   ResourceKey SrcKey) override {
    std::lock_guard<std::mutex> Lock(P.PlatformMutex);
    auto I = P.States.find(&JD);
    if (I == P.States.end())
      return;
    JITDylibState &State = I->second;
    for (std::vector<Structor> *List : {&State.Pending, &State.Finis})
      for (Structor &S : *List)
        if (S.Key == SrcKey)
          S.Key = DstKey;
    if (State.Finalize && State.FinalizeKey == SrcKey)
      State.FinalizeKey = DstKey;
  }

private:
  // 配列は、グラフのセクションの中をアドレスの順（入力の順）に読む。
  Error recordStructors(MaterializationResponsibility &MR,
                        jitlink::LinkGraph &G) {
    std::vector<Structor> Found;
    uint32_t Index = 0;
    for (jitlink::Section &Sec : G.sections()) {
      std::optional<jitlink::NOSStructorSection> Kind =
          jitlink::getNOSStructorSection(Sec.getName());
      if (!Kind)
        continue;
      SmallVector<jitlink::Block *, 0> Blocks(Sec.blocks());
      sort(Blocks, [](const jitlink::Block *A, const jitlink::Block *B) {
        return A->getAddress() < B->getAddress();
      });
      for (jitlink::Block *B : Blocks) {
        ArrayRef<char> Content = B->getContent();
        if (Content.size() % 8)
          return make_error<StringError>(
              G.getName() + "：" + Sec.getName() +
                  " の配列の大きさが 8 の倍数でない",
              inconvertibleErrorCode());
        for (size_t I = 0; I < Content.size(); I += 8) {
          uint64_t Function = support::endian::read64le(Content.data() + I);
          // 定義の無い弱い参照の関数は 0。
          if (Function)
            Found.push_back({Kind->IsFini, Kind->Priority, 0, Index++,
                             ExecutorAddr(Function), 0});
        }
      }
    }
    std::lock_guard<std::mutex> Lock(P.PlatformMutex);
    // init のシンボルの無いオブジェクトは、ここで足したことにする。
    JITDylibState &State = P.States[&MR.getTargetJITDylib()];
    uint64_t Object;
    if (auto I = State.AddOrder.find(MR.getInitializerSymbol());
        I != State.AddOrder.end()) {
      Object = I->second;
      State.AddOrder.erase(I);
    } else {
      Object = P.NextObject++;
    }
    for (Structor &S : Found)
      S.Object = Object;
    P.InFlight[&MR] = std::move(Found);
    return Error::success();
  }

  NOSPlatform &P;
};

void NOSThreadLocalPlugin::modifyPassConfig(MaterializationResponsibility &MR,
                                            jitlink::LinkGraph &G,
                                            jitlink::PassConfiguration &Config) {
  if (!G.findSectionByName(jitlink::NOSTLSDescriptorSectionName))
    return;
  Config.PostFixupPasses.push_back(
      [this, &MR](jitlink::LinkGraph &G) { return createModule(MR, G); });
}

Error NOSThreadLocalPlugin::createModule(MaterializationResponsibility &MR,
                                         jitlink::LinkGraph &G) {
  jitlink::Section *DS = G.findSectionByName(jitlink::NOSTLSDescriptorSectionName);
  jitlink::Section *TS = G.findSectionByName(jitlink::NOSTLSTemplateSectionName);
  if (!DS || DS->blocks().empty())
    return Error::success();
  // ディスクリプターは、このグラフに定義された TLS のシンボルだけを指すので、
  // テンプレートはいつもある。
  if (!TS || TS->blocks().empty())
    return make_error<StringError>(G.getName() +
                                       "：TLS のディスクリプターがあるのに " +
                                       "TLS ブロックのテンプレートが無い",
                                   inconvertibleErrorCode());
#if defined(__nocturne__)
  jitlink::Block &Template = **TS->blocks().begin();
  ArrayRef<char> Initial = Template.getContent();
  n_result Number = n_tls_module_create(
      Template.getSize(), Template.getAlignment(),
      reinterpret_cast<const uint8_t *>(Initial.data()), Initial.size());
  if (Number < 0)
    return make_error<StringError>(
        G.getName() + "：JIT のコードの TLS を作れない：" +
            nocturneResultText(Number),
        inconvertibleErrorCode());
  uint64_t Resolver = uint64_t(reinterpret_cast<uintptr_t>(&__nos_tls_resolve));
  for (jitlink::Block *B : DS->blocks()) {
    MutableArrayRef<char> Words = B->getAlreadyMutableContent();
    uint64_t Offset = support::endian::read64le(Words.data() + 8);
    support::endian::write64le(Words.data(), Resolver);
    support::endian::write64le(Words.data() + 8,
                               uint64_t(uint32_t(Number)) << 32 | Offset);
  }
  std::lock_guard<std::mutex> Lock(Mutex);
  InFlight[&MR].push_back(uint32_t(Number));
  return Error::success();
#else
  return make_error<StringError>(
      G.getName() + "：JIT のコードの TLS は、Nocturne のプロセスの中の実行側" +
          "だけが作れる",
      inconvertibleErrorCode());
#endif
}

Error NOSThreadLocalPlugin::release(ArrayRef<uint32_t> Numbers) {
#if defined(__nocturne__)
  for (uint32_t Number : Numbers)
    if (n_result R = n_tls_module_release(Number); R < 0)
      return make_error<StringError>(
          "JIT のコードの TLS の番号 " + Twine(Number) + " を返せない：" +
              nocturneResultText(R),
          inconvertibleErrorCode());
#endif
  return Error::success();
}

Error NOSThreadLocalPlugin::notifyEmitted(MaterializationResponsibility &MR) {
  SmallVector<uint32_t, 1> Numbers;
  {
    std::lock_guard<std::mutex> Lock(Mutex);
    auto I = InFlight.find(&MR);
    if (I == InFlight.end())
      return Error::success();
    Numbers = std::move(I->second);
    InFlight.erase(I);
  }
  // リソースキーが無い（追跡が外れた）なら、番号を使うコードは残らない。
  if (Error E = MR.withResourceKeyDo([&](ResourceKey K) {
        std::lock_guard<std::mutex> Lock(Mutex);
        append_range(Modules[K], Numbers);
        Numbers.clear();
      }))
    return joinErrors(std::move(E), release(Numbers));
  return Error::success();
}

Error NOSThreadLocalPlugin::notifyFailed(MaterializationResponsibility &MR) {
  SmallVector<uint32_t, 1> Numbers;
  {
    std::lock_guard<std::mutex> Lock(Mutex);
    auto I = InFlight.find(&MR);
    if (I == InFlight.end())
      return Error::success();
    Numbers = std::move(I->second);
    InFlight.erase(I);
  }
  return release(Numbers);
}

Error NOSThreadLocalPlugin::notifyRemovingResources(JITDylib &JD,
                                                    ResourceKey K) {
  SmallVector<uint32_t, 1> Numbers;
  {
    std::lock_guard<std::mutex> Lock(Mutex);
    auto I = Modules.find(K);
    if (I == Modules.end())
      return Error::success();
    Numbers = std::move(I->second);
    Modules.erase(I);
  }
  return release(Numbers);
}

void NOSThreadLocalPlugin::notifyTransferringResources(JITDylib &JD,
                                                       ResourceKey DstKey,
                                                       ResourceKey SrcKey) {
  std::lock_guard<std::mutex> Lock(Mutex);
  auto I = Modules.find(SrcKey);
  if (I == Modules.end())
    return;
  SmallVector<uint32_t, 1> Numbers = std::move(I->second);
  Modules.erase(I);
  append_range(Modules[DstKey], Numbers);
}

NOSPlatform::NOSPlatform(ObjectLinkingLayer &ObjLinkingLayer)
    : ES(ObjLinkingLayer.getExecutionSession()),
      ObjLinkingLayer(ObjLinkingLayer),
      DSOHandleSymbol(ES.intern("__dso_handle")) {}

Expected<std::unique_ptr<NOSPlatform>>
NOSPlatform::Create(ObjectLinkingLayer &ObjLinkingLayer) {
  const Triple &TT = ObjLinkingLayer.getExecutionSession().getTargetTriple();
  if (TT.getArch() != Triple::x86_64)
    return make_error<StringError>("NOSPlatform：アーキテクチャー " +
                                       TT.getArchName() + " は扱えない",
                                   inconvertibleErrorCode());
  std::unique_ptr<NOSPlatform> P(new NOSPlatform(ObjLinkingLayer));
  ObjLinkingLayer.addPlugin(std::make_unique<NOSPlatformPlugin>(*P));
  return std::move(P);
}

Error NOSPlatform::setupJITDylib(JITDylib &JD) {
  return JD.define(std::make_unique<DSOHandleMaterializationUnit>(*this));
}

Error NOSPlatform::teardownJITDylib(JITDylib &JD) {
  std::lock_guard<std::mutex> Lock(PlatformMutex);
  States.erase(&JD);
  return Error::success();
}

Error NOSPlatform::notifyAdding(ResourceTracker &RT,
                                const MaterializationUnit &MU) {
  if (const SymbolStringPtr &InitSymbol = MU.getInitializerSymbol()) {
    std::lock_guard<std::mutex> Lock(PlatformMutex);
    JITDylibState &State = States[&RT.getJITDylib()];
    State.InitSymbols.add(InitSymbol,
                          SymbolLookupFlags::WeaklyReferencedSymbol);
    State.AddOrder[InitSymbol] = NextObject++;
  }
  return Error::success();
}

Error NOSPlatform::notifyRemoving(ResourceTracker &RT) {
  return Error::success();
}

std::vector<JITDylib *> NOSPlatform::dependencyOrder(JITDylib &JD) {
  std::vector<JITDylib *> Order;
  DenseSet<JITDylib *> Seen;
  // 依存の連なりの深さだけ再帰する。
  std::function<void(JITDylib &)> Visit = [&](JITDylib &D) {
    if (!Seen.insert(&D).second)
      return;
    JITDylibSearchOrder Links =
        D.withLinkOrderDo([](const JITDylibSearchOrder &O) { return O; });
    for (auto &[Dep, Flags] : Links)
      Visit(*Dep);
    Order.push_back(&D);
  };
  Visit(JD);
  return Order;
}

Error NOSPlatform::initialize(JITDylib &JD) {
  std::vector<JITDylib *> Order = dependencyOrder(JD);
  for (JITDylib *D : Order) {
    SymbolLookupSet InitSymbols;
    {
      std::lock_guard<std::mutex> Lock(PlatformMutex);
      auto I = States.find(D);
      if (I != States.end())
        std::swap(InitSymbols, I->second.InitSymbols);
    }
    if (InitSymbols.empty())
      continue;
    // INIT を持つオブジェクトを実体化する（init のシンボルは副作用だけの記号）。
    if (Expected<SymbolMap> R = ES.lookup(
            makeJITDylibSearchOrder(D, JITDylibLookupFlags::MatchAllSymbols),
            std::move(InitSymbols), LookupKind::Static, SymbolState::Ready);
        !R)
      return R.takeError();
  }
  for (JITDylib *D : Order)
    if (Error E = runInits(*D))
      return E;
  return Error::success();
}

Error NOSPlatform::runInits(JITDylib &JD) {
  auto RunsBefore = [](const Structor &A, const Structor &B) {
    return std::tie(A.Priority, A.Object, A.Index) <
           std::tie(B.Priority, B.Object, B.Index);
  };
  std::vector<Structor> Inits;
  {
    std::lock_guard<std::mutex> Lock(PlatformMutex);
    auto I = States.find(&JD);
    if (I == States.end())
      return Error::success();
    std::vector<Structor> Finis;
    for (const Structor &S : I->second.Pending)
      (S.IsFini ? Finis : Inits).push_back(S);
    I->second.Pending.clear();
    sort(Finis, RunsBefore);
    append_range(I->second.Finis, Finis);
  }
  sort(Inits, RunsBefore);
  for (const Structor &S : Inits)
    if (Expected<int32_t> R =
            ES.getExecutorProcessControl().runAsVoidFunction(S.Function);
        !R)
      return R.takeError();
  return Error::success();
}

Error NOSPlatform::deinitialize(JITDylib &JD) {
  std::vector<JITDylib *> Order = dependencyOrder(JD);
  for (JITDylib *D : reverse(Order))
    if (Error E = runFinis(*D))
      return E;
  return Error::success();
}

Error NOSPlatform::runFinis(JITDylib &JD) {
  std::vector<Structor> Finis;
  ExecutorAddr Finalize;
  {
    std::lock_guard<std::mutex> Lock(PlatformMutex);
    auto I = States.find(&JD);
    if (I == States.end())
      return Error::success();
    std::swap(Finis, I->second.Finis);
    Finalize = I->second.Finalize;
  }
  ExecutorProcessControl &EPC = ES.getExecutorProcessControl();
  if (Finalize)
    if (Expected<int32_t> R = EPC.runAsVoidFunction(Finalize); !R)
      return R.takeError();
  for (const Structor &S : reverse(Finis))
    if (Expected<int32_t> R = EPC.runAsVoidFunction(S.Function); !R)
      return R.takeError();
  return Error::success();
}
