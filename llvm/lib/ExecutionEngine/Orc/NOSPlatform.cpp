//===------ NOSPlatform.cpp - Utilities for executing .NOS in ORC ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/ExecutionEngine/Orc/NOSPlatform.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/ExecutionEngine/JITLink/JITLink.h"
#include "llvm/ExecutionEngine/JITLink/NOS.h"
#include "llvm/ExecutionEngine/Orc/ExecutorProcessControl.h"
#include "llvm/Object/NOS.h"
#include "llvm/Support/Debug.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/Error.h"
#include <algorithm>
#include <cstring>

#if defined(__nocturne__)
#include <nocturne/core.h>
#endif

#define DEBUG_TYPE "orc"

using namespace llvm;
using namespace llvm::orc;

namespace {

static Error sortAndValidateNOSUnwindBlock(jitlink::Block &B) {
  size_t Size = B.getSize();
  if (Size == 0)
    return Error::success();
  if (Size % sizeof(nos_obj_unwind) != 0)
    return make_error<StringError>(
        "NOS unwind block size is not a multiple of 80 bytes",
        inconvertibleErrorCode());

  size_t Count = Size / sizeof(nos_obj_unwind);
  MutableArrayRef<char> Buf = B.getAlreadyMutableContent();
  auto *Bytes = reinterpret_cast<uint8_t *>(Buf.data());

  std::vector<nos_obj_unwind> Records;
  Records.reserve(Count);
  for (size_t I = 0; I < Count; ++I)
    Records.push_back(object::readNOSStruct<nos_obj_unwind>(
        Bytes + I * sizeof(nos_obj_unwind)));

  llvm::stable_sort(Records,
                    [](const nos_obj_unwind &A, const nos_obj_unwind &B) {
                      return A.start < B.start;
                    });

  for (size_t I = 0; I < Count; ++I) {
    uint64_t Words[sizeof(nos_obj_unwind) / sizeof(uint64_t)];
    std::memcpy(Words, &Records[I], sizeof(nos_obj_unwind));
    uint8_t *Dst = Bytes + I * sizeof(nos_obj_unwind);
    for (size_t W = 0; W < sizeof(nos_obj_unwind) / sizeof(uint64_t); ++W)
      support::endian::write64le(Dst + W * sizeof(uint64_t), Words[W]);
  }
  return Error::success();
}

} // namespace

namespace llvm {
namespace orc {

NOSPlatform::NOSPlatform(ExecutionSession &ES,
                         ObjectLinkingLayer &ObjLinkingLayer)
    : ES(ES), ObjLinkingLayer(ObjLinkingLayer) {
  ObjLinkingLayer.addPlugin(std::make_unique<NOSPlatformPlugin>(*this));
}

Expected<std::unique_ptr<NOSPlatform>>
NOSPlatform::Create(ObjectLinkingLayer &ObjLinkingLayer) {
  auto &ES = ObjLinkingLayer.getExecutionSession();
  return std::unique_ptr<NOSPlatform>(new NOSPlatform(ES, ObjLinkingLayer));
}

Error NOSPlatform::setupJITDylib(JITDylib &JD) { return Error::success(); }

Error NOSPlatform::teardownJITDylib(JITDylib &JD) {
  std::lock_guard<std::mutex> Lock(PlatformMutex);
  InitSymbols.erase(&JD);
  PendingConstructors.erase(&JD);
  UnwindByJD.erase(&JD);
  return Error::success();
}

Error NOSPlatform::notifyAdding(ResourceTracker &RT,
                                const MaterializationUnit &MU) {
  const auto &InitSym = MU.getInitializerSymbol();
  if (!InitSym)
    return Error::success();

  std::lock_guard<std::mutex> Lock(PlatformMutex);
  InitSymbols[&RT.getJITDylib()].add(InitSym,
                                     SymbolLookupFlags::WeaklyReferencedSymbol);
  return Error::success();
}

Error NOSPlatform::notifyRemoving(ResourceTracker &RT) {
  return Error::success();
}

Error NOSPlatform::initialize(JITDylib &JD) {
  DenseMap<JITDylib *, SymbolLookupSet> LookupMap;
  {
    std::lock_guard<std::mutex> Lock(PlatformMutex);
    auto It = InitSymbols.find(&JD);
    if (It != InitSymbols.end() && !It->second.empty()) {
      LookupMap[&JD] = std::move(It->second);
      InitSymbols.erase(It);
    }
  }

  if (!LookupMap.empty()) {
    auto Res = Platform::lookupInitSymbols(ES, LookupMap);
    if (!Res)
      return Res.takeError();
  }

  std::vector<ExecutorAddr> Ctors;
  {
    std::lock_guard<std::mutex> Lock(PlatformMutex);
    auto It = PendingConstructors.find(&JD);
    if (It != PendingConstructors.end()) {
      Ctors = std::move(It->second);
      PendingConstructors.erase(It);
    }
  }

  auto &EPC = ES.getExecutorProcessControl();
  for (ExecutorAddr FnAddr : Ctors) {
    if (!FnAddr)
      continue;
    if (auto Res = EPC.runAsVoidFunction(FnAddr)) {
      (void)*Res;
    } else {
      return Res.takeError();
    }
  }

  return Error::success();
}

Error NOSPlatform::deinitialize(JITDylib &JD) {
  std::lock_guard<std::mutex> Lock(PlatformMutex);
  InitSymbols.erase(&JD);
  PendingConstructors.erase(&JD);
  UnwindByJD.erase(&JD);
  return Error::success();
}

std::vector<NOSPlatform::UnwindRegistration>
NOSPlatform::getUnwindRegistrations(JITDylib &JD) const {
  std::vector<UnwindRegistration> Result;
  std::lock_guard<std::mutex> Lock(PlatformMutex);
  auto JDIt = UnwindByJD.find(&JD);
  if (JDIt == UnwindByJD.end())
    return Result;
  for (const auto &KV : JDIt->second)
    llvm::append_range(Result, KV.second);
  return Result;
}

void NOSPlatform::NOSPlatformPlugin::modifyPassConfig(
    MaterializationResponsibility &MR, jitlink::LinkGraph &G,
    jitlink::PassConfiguration &Config) {
  if (!G.getTargetTriple().isOSBinFormatNOS())
    return;

  if (const SymbolStringPtr &InitSym = MR.getInitializerSymbol()) {
    Config.PrePrunePasses.push_back(
        [InitSym](jitlink::LinkGraph &LG) -> Error {
          if (!LG.findAbsoluteSymbolByName(InitSym) &&
              !LG.findDefinedSymbolByName(InitSym)) {
            LG.addAbsoluteSymbol(InitSym, ExecutorAddr(), /*Size=*/0,
                                 jitlink::Linkage::Strong,
                                 jitlink::Scope::SideEffectsOnly,
                                 /*IsLive=*/true);
          }
          return Error::success();
        });
  }

  Config.PostFixupPasses.push_back([this, &MR](jitlink::LinkGraph &LG) {
    return recordConstructorsAndUnwind(MR, LG);
  });
}

Error NOSPlatform::NOSPlatformPlugin::recordConstructorsAndUnwind(
    MaterializationResponsibility &MR, jitlink::LinkGraph &G) {
  std::vector<ExecutorAddr> Ctors;
  if (jitlink::Section *CtorSec =
          G.findSectionByName(jitlink::NOSConstructorsSectionName)) {
    SmallVector<jitlink::Block *, 8> Blocks(CtorSec->blocks().begin(),
                                            CtorSec->blocks().end());
    llvm::sort(Blocks, [](const jitlink::Block *A, const jitlink::Block *B) {
      return A->getAddress() < B->getAddress();
    });
    for (jitlink::Block *B : Blocks) {
      if (B->getSize() % sizeof(uint64_t) != 0)
        return make_error<StringError>(
            "NOS constructors block size is not a multiple of 8 bytes",
            inconvertibleErrorCode());
      ArrayRef<char> Content = B->getContent();
      for (size_t Off = 0; Off < Content.size(); Off += sizeof(uint64_t)) {
        uint64_t Addr = support::endian::read64le(Content.data() + Off);
        if (Addr != 0)
          Ctors.push_back(ExecutorAddr(Addr));
      }
    }
  }

  std::vector<UnwindRegistration> Unwinds;
  if (jitlink::Section *UnwindSec =
          G.findSectionByName(jitlink::NOSUnwindSectionName)) {
    ExecutorAddr ImageBase;
    if (jitlink::Symbol *HdrSym = G.findAbsoluteSymbolByName(
            G.intern(jitlink::NOSImageHeaderSymbolName))) {
      ImageBase = HdrSym->getAddress();
    }
    for (jitlink::Block *B : UnwindSec->blocks()) {
      if (Error Err = sortAndValidateNOSUnwindBlock(*B))
        return Err;
      uint64_t Count = B->getSize() / sizeof(nos_obj_unwind);
      if (Count > 0)
        Unwinds.push_back({ImageBase, B->getAddress(), Count});
    }
  }

  if (Ctors.empty() && Unwinds.empty())
    return Error::success();

  return MR.withResourceKeyDo([&](ResourceKey K) {
    std::lock_guard<std::mutex> Lock(P.PlatformMutex);
    JITDylib &JD = MR.getTargetJITDylib();
    if (!Ctors.empty()) {
      llvm::append_range(P.PendingConstructors[&JD], Ctors);
      llvm::append_range(P.ConstructorsByKey[K], Ctors);
    }
    if (!Unwinds.empty())
      llvm::append_range(P.UnwindByJD[&JD][K], Unwinds);
  });
}

Error NOSPlatform::NOSPlatformPlugin::notifyFailed(
    MaterializationResponsibility &MR) {
  return Error::success();
}

Error NOSPlatform::NOSPlatformPlugin::notifyRemovingResources(JITDylib &JD,
                                                              ResourceKey K) {
  std::lock_guard<std::mutex> Lock(P.PlatformMutex);
  P.ConstructorsByKey.erase(K);
  auto JDIt = P.UnwindByJD.find(&JD);
  if (JDIt != P.UnwindByJD.end())
    JDIt->second.erase(K);
  return Error::success();
}

void NOSPlatform::NOSPlatformPlugin::notifyTransferringResources(
    JITDylib &JD, ResourceKey DstKey, ResourceKey SrcKey) {
  std::lock_guard<std::mutex> Lock(P.PlatformMutex);
  auto CIt = P.ConstructorsByKey.find(SrcKey);
  if (CIt != P.ConstructorsByKey.end()) {
    llvm::append_range(P.ConstructorsByKey[DstKey], CIt->second);
    P.ConstructorsByKey.erase(CIt);
  }
  auto JDIt = P.UnwindByJD.find(&JD);
  if (JDIt != P.UnwindByJD.end()) {
    auto UIt = JDIt->second.find(SrcKey);
    if (UIt != JDIt->second.end()) {
      llvm::append_range(JDIt->second[DstKey], UIt->second);
      JDIt->second.erase(UIt);
    }
  }
}

// --- NOSThreadLocalPlugin ---

NOSThreadLocalPlugin::~NOSThreadLocalPlugin() {
  std::lock_guard<std::mutex> Lock(TLSMutex);
  for (auto &KV : ModulesByKey) {
    for (uint64_t Idx : KV.second)
      releaseTLSModule(Idx);
  }
  ModulesByKey.clear();
}

void NOSThreadLocalPlugin::releaseTLSModule(uint64_t ThreadIndex) {
#if defined(__nocturne__)
  if (ThreadIndex != 0)
    (void)n_tls_module_release(ThreadIndex);
#else
  (void)ThreadIndex;
#endif
}

void NOSThreadLocalPlugin::modifyPassConfig(
    MaterializationResponsibility &MR, jitlink::LinkGraph &G,
    jitlink::PassConfiguration &Config) {
  if (!G.getTargetTriple().isOSBinFormatNOS())
    return;

  Config.PostFixupPasses.push_back(
      [this, &MR](jitlink::LinkGraph &LG) { return setupTLSModule(MR, LG); });
}

Error NOSThreadLocalPlugin::setupTLSModule(MaterializationResponsibility &MR,
                                           jitlink::LinkGraph &G) {
  jitlink::Section *IdxSec =
      G.findSectionByName(jitlink::NOSThreadIndexSectionName);
  if (!IdxSec || IdxSec->empty())
    return Error::success();

  uint64_t TotalBytes = 8;
  uint64_t Align = 8;
  const void *InitialData = nullptr;
  uint64_t InitialBytes = 0;

  if (jitlink::Section *DataSec =
          G.findSectionByName(jitlink::NOSThreadDataSectionName)) {
    if (!DataSec->empty()) {
      jitlink::Block *TLSBlock = *DataSec->blocks().begin();
      TotalBytes = std::max<uint64_t>(TLSBlock->getSize(), 1);
      Align = std::max<uint64_t>(TLSBlock->getAlignment(), 1);
      if (!TLSBlock->isZeroFill() && TLSBlock->getSize() > 0) {
        InitialData = TLSBlock->getContent().data();
        InitialBytes = TLSBlock->getSize();
      }
    }
  }

  uint64_t ThreadIndex = 0;
#if defined(__nocturne__)
  n_result R = n_tls_module_create(TotalBytes, Align, InitialData, InitialBytes);
  if (R < 0)
    return make_error<StringError>("n_tls_module_create failed for " +
                                       G.getName(),
                                   inconvertibleErrorCode());
  ThreadIndex = static_cast<uint64_t>(R);
#else
  (void)TotalBytes;
  (void)Align;
  (void)InitialData;
  (void)InitialBytes;
  ThreadIndex = NextThreadIndex.fetch_add(1, std::memory_order_relaxed);
#endif

  for (jitlink::Block *B : IdxSec->blocks()) {
    if (B->getSize() < sizeof(uint64_t)) {
      releaseTLSModule(ThreadIndex);
      return make_error<StringError>(
          "NOS thread_index block smaller than 8 bytes in " + G.getName(),
          inconvertibleErrorCode());
    }
    support::endian::write64le(B->getAlreadyMutableContent().data(),
                               ThreadIndex);
  }

  if (Error Err = MR.withResourceKeyDo([&](ResourceKey K) {
        std::lock_guard<std::mutex> Lock(TLSMutex);
        ModulesByKey[K].push_back(ThreadIndex);
      })) {
    releaseTLSModule(ThreadIndex);
    return Err;
  }

  return Error::success();
}

Error NOSThreadLocalPlugin::notifyFailed(MaterializationResponsibility &MR) {
  return Error::success();
}

Error NOSThreadLocalPlugin::notifyRemovingResources(JITDylib &JD,
                                                    ResourceKey K) {
  std::vector<uint64_t> ToRelease;
  {
    std::lock_guard<std::mutex> Lock(TLSMutex);
    auto It = ModulesByKey.find(K);
    if (It != ModulesByKey.end()) {
      ToRelease = std::move(It->second);
      ModulesByKey.erase(It);
    }
  }
  for (uint64_t Idx : ToRelease)
    releaseTLSModule(Idx);
  return Error::success();
}

void NOSThreadLocalPlugin::notifyTransferringResources(JITDylib &JD,
                                                       ResourceKey DstKey,
                                                       ResourceKey SrcKey) {
  std::lock_guard<std::mutex> Lock(TLSMutex);
  auto It = ModulesByKey.find(SrcKey);
  if (It != ModulesByKey.end()) {
    llvm::append_range(ModulesByKey[DstKey], It->second);
    ModulesByKey.erase(It);
  }
}

} // end namespace orc
} // end namespace llvm
