//===--- NOS_x86_64.h - JIT link functions for .NOS/x86-64 ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOBJ の x86-64 のグラフの辺と、それを結ぶ関数。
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

/// x86_64::EdgeKind_x86_64 に足す、.NOS の辺。
enum EdgeKind_NOS_x86_64 : Edge::Kind {
  /// グラフの基 B（getNOSGraphBase）からの差（docs/nos.md の 5.4 の IMAGE64）：
  ///   Fixup <- Target + Addend - B : uint64
  Image64 = x86_64::FirstPlatformRelocation,
};

/// x86-64 の辺と .NOS の辺の名前。
LLVM_ABI const char *getEdgeKindName(Edge::Kind K);

} // end namespace nos_x86_64

/// Link the given .NOS x86-64 LinkGraph.
LLVM_ABI void link_NOS_x86_64(std::unique_ptr<LinkGraph> G,
                              std::unique_ptr<JITLinkContext> Ctx);

} // end namespace jitlink
} // end namespace llvm

#endif // LLVM_EXECUTIONENGINE_JITLINK_NOS_X86_64_H
