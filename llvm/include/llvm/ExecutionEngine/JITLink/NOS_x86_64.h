//===--- NOS_x86_64.h - JIT link functions for .NOS/x86-64 ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// JITLink functions and edge kinds for Nocturne .NOBJ x86-64 objects.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_EXECUTIONENGINE_JITLINK_NOS_X86_64_H
#define LLVM_EXECUTIONENGINE_JITLINK_NOS_X86_64_H

#include "llvm/ExecutionEngine/JITLink/JITLink.h"
#include "llvm/ExecutionEngine/JITLink/x86_64.h"
#include "llvm/Support/Compiler.h"

namespace llvm {
namespace jitlink {
namespace nos_x86_64 {

/// .NOS-specific x86-64 edge kinds extending x86_64::EdgeKind_x86_64.
enum EdgeKind_NOS_x86_64 : Edge::Kind {
  /// Image-base-relative 64-bit offset:
  ///   Fixup <- Target - ImageBase + Addend : uint64
  Image64 = x86_64::FirstPlatformRelocation,

  /// 32-bit offset within the graph's TLS template block:
  ///   Fixup <- (Target - TLSBase) + Addend : uint32
  Thread32,

  /// 64-bit offset within the graph's TLS template block:
  ///   Fixup <- (Target - TLSBase) + Addend : uint64
  Thread64,

  /// Requests an 8-byte import word in $__NOS_BOUND for Target and transforms
  /// the edge to x86_64::PCRel32 targeting that import word:
  ///   Fixup <- ImportSlot - (Fixup + 4) + Addend : int32
  RequestImportSlotAndTransformToPCRel32,
};

/// Returns the string name of an x86-64 or .NOS-specific x86-64 edge kind.
LLVM_ABI const char *getEdgeKindName(Edge::Kind K);

} // end namespace nos_x86_64

/// Create a LinkGraph from a .NOBJ x86-64 relocatable object.
LLVM_ABI Expected<std::unique_ptr<LinkGraph>>
createLinkGraphFromNOSObject_x86_64(MemoryBufferRef ObjectBuffer,
                                    std::shared_ptr<orc::SymbolStringPool> SSP);

/// Link the given .NOS x86-64 LinkGraph.
LLVM_ABI void link_NOS_x86_64(std::unique_ptr<LinkGraph> G,
                              std::unique_ptr<JITLinkContext> Ctx);

} // end namespace jitlink
} // end namespace llvm

#endif // LLVM_EXECUTIONENGINE_JITLINK_NOS_X86_64_H
