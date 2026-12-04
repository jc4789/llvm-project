//===---- NOS_x86_64.cpp - JIT linker implementation for .NOS/x86-64 ------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/ExecutionEngine/JITLink/NOS_x86_64.h"
#include "JITLinkGeneric.h"
#include "NOSLinkGraphBuilder.h"
#include "llvm/ExecutionEngine/JITLink/NOS.h"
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
      : JITLinker(std::move(Ctx), std::move(G), std::move(PassConfig)) {
    getPassConfig().PostAllocationPasses.push_back([this](LinkGraph &G) {
      Base = getNOSGraphBase(G);
      return Error::success();
    });
  }

private:
  orc::ExecutorAddr Base;

  Error applyFixup(LinkGraph &G, Block &B, const Edge &E) const {
    if (E.getKind() == nos_x86_64::Image64) {
      support::endian::write64le(
          B.getAlreadyMutableContent().data() + E.getOffset(),
          (E.getTarget().getAddress() - Base) + E.getAddend());
      return Error::success();
    }
    return x86_64::applyFixup(G, B, E, nullptr);
  }
};

} // namespace

namespace llvm {
namespace jitlink {

const char *nos_x86_64::getEdgeKindName(Edge::Kind K) {
  if (K == nos_x86_64::Image64)
    return "NOS_Image64";
  return x86_64::getEdgeKindName(K);
}

void link_NOS_x86_64(std::unique_ptr<LinkGraph> G,
                     std::unique_ptr<JITLinkContext> Ctx) {
  PassConfiguration Config;
  if (Ctx->shouldAddDefaultTargetPasses(G->getTargetTriple())) {
    if (auto MarkLive = Ctx->getMarkLivePass(G->getTargetTriple()))
      Config.PrePrunePasses.push_back(std::move(MarkLive));
    else
      Config.PrePrunePasses.push_back(markAllSymbolsLive);
  }
  addNOSPasses(Config);
  if (Error Err = Ctx->modifyPassConfig(*G, Config))
    return Ctx->notifyFailed(std::move(Err));
  NOSJITLinker_x86_64::link(std::move(Ctx), std::move(G), std::move(Config));
}

const NOSArchitecture NOSArchitecture_x86_64 = {
    Triple::x86_64,
    {x86_64::Pointer64, x86_64::Delta32, x86_64::Delta64, nos_x86_64::Image64},
    nos_x86_64::getEdgeKindName,
    link_NOS_x86_64,
};

} // end namespace jitlink
} // end namespace llvm
