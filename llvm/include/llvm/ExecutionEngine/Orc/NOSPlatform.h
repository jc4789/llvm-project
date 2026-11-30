//===-- NOSPlatform.h - Utilities for executing .NOS in ORC -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Nocturne .NOS ORC platform (constructors, 80-byte unwind registration) and
// per-thread TLS plugin.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_EXECUTIONENGINE_ORC_NOSPLATFORM_H
#define LLVM_EXECUTIONENGINE_ORC_NOSPLATFORM_H

#include "llvm/ADT/DenseMap.h"
#include "llvm/ExecutionEngine/Orc/Core.h"
#include "llvm/ExecutionEngine/Orc/ObjectLinkingLayer.h"
#include "llvm/ExecutionEngine/Orc/Shared/ExecutorAddress.h"
#include "llvm/Support/Compiler.h"
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace llvm {
namespace orc {

/// Mediates between Nocturne .NOBJ initialization (NOS_CHUNK_CONSTRUCTORS),
/// 80-byte unwind tables (NOS_CHUNK_UNWIND), and ExecutionSession state.
class LLVM_ABI NOSPlatform : public Platform {
public:
  struct UnwindRegistration {
    ExecutorAddr ImageBase;
    ExecutorAddr TableAddr;
    uint64_t EntryCount = 0;
  };

  static Expected<std::unique_ptr<NOSPlatform>>
  Create(ObjectLinkingLayer &ObjLinkingLayer);

  ExecutionSession &getExecutionSession() const { return ES; }
  ObjectLinkingLayer &getObjectLinkingLayer() const { return ObjLinkingLayer; }

  Error setupJITDylib(JITDylib &JD) override;
  Error teardownJITDylib(JITDylib &JD) override;
  Error notifyAdding(ResourceTracker &RT,
                     const MaterializationUnit &MU) override;
  Error notifyRemoving(ResourceTracker &RT) override;

  /// Materializes pending initializers in JD and runs all pending constructors
  /// (from NOS_CHUNK_CONSTRUCTORS) in order.
  Error initialize(JITDylib &JD);

  /// Cleans up tracked initialization and unwind registrations for JD.
  Error deinitialize(JITDylib &JD);

  /// Returns currently registered 80-byte unwind tables for JD.
  std::vector<UnwindRegistration> getUnwindRegistrations(JITDylib &JD) const;

private:
  class NOSPlatformPlugin : public ObjectLinkingLayer::Plugin {
  public:
    NOSPlatformPlugin(NOSPlatform &P) : P(P) {}

    void modifyPassConfig(MaterializationResponsibility &MR,
                          jitlink::LinkGraph &G,
                          jitlink::PassConfiguration &Config) override;
    Error notifyFailed(MaterializationResponsibility &MR) override;
    Error notifyRemovingResources(JITDylib &JD, ResourceKey K) override;
    void notifyTransferringResources(JITDylib &JD, ResourceKey DstKey,
                                     ResourceKey SrcKey) override;

  private:
    Error recordConstructorsAndUnwind(MaterializationResponsibility &MR,
                                      jitlink::LinkGraph &G);
    NOSPlatform &P;
  };

  NOSPlatform(ExecutionSession &ES, ObjectLinkingLayer &ObjLinkingLayer);

  ExecutionSession &ES;
  ObjectLinkingLayer &ObjLinkingLayer;

  mutable std::mutex PlatformMutex;
  DenseMap<JITDylib *, SymbolLookupSet> InitSymbols;
  DenseMap<JITDylib *, std::vector<ExecutorAddr>> PendingConstructors;
  DenseMap<ResourceKey, std::vector<ExecutorAddr>> ConstructorsByKey;
  DenseMap<JITDylib *, DenseMap<ResourceKey, std::vector<UnwindRegistration>>>
      UnwindByJD;
};

/// ObjectLinkingLayer plugin providing per-thread TLS module indices for
/// .NOBJ graphs using NOS_CHUNK_THREAD_DATA / NOS_CHUNK_THREAD_ZERO and
/// NOS_RELOC_THREAD_INDEX_RELATIVE32.
class LLVM_ABI NOSThreadLocalPlugin : public ObjectLinkingLayer::Plugin {
public:
  NOSThreadLocalPlugin() = default;
  ~NOSThreadLocalPlugin() override;

  void modifyPassConfig(MaterializationResponsibility &MR,
                        jitlink::LinkGraph &G,
                        jitlink::PassConfiguration &Config) override;
  Error notifyFailed(MaterializationResponsibility &MR) override;
  Error notifyRemovingResources(JITDylib &JD, ResourceKey K) override;
  void notifyTransferringResources(JITDylib &JD, ResourceKey DstKey,
                                   ResourceKey SrcKey) override;

private:
  Error setupTLSModule(MaterializationResponsibility &MR,
                       jitlink::LinkGraph &G);
  static void releaseTLSModule(uint64_t ThreadIndex);

  std::mutex TLSMutex;
  DenseMap<ResourceKey, std::vector<uint64_t>> ModulesByKey;
#if !defined(__nocturne__)
  std::atomic<uint64_t> NextThreadIndex{1};
#endif
};

} // end namespace orc
} // end namespace llvm

#endif // LLVM_EXECUTIONENGINE_ORC_NOSPLATFORM_H
