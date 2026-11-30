//===----------- NOS.cpp - Generic JIT link functions for .NOS ------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/ExecutionEngine/JITLink/NOS.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/ExecutionEngine/JITLink/NOS_x86_64.h"
#include "llvm/Object/NOS.h"
#include "llvm/Support/Endian.h"

#define DEBUG_TYPE "jitlink"

namespace llvm {
namespace jitlink {

Scope getNOSSymbolScope(const object::NOSObjectFile &Obj, uint64_t SymIndex) {
  const nos_symbol &Y = Obj.getNOSSymbol(SymIndex);
  if (!(Y.flags & NOS_SYM_DEFINED))
    return Scope::Local;
  if (Y.scope == NOS_SCOPE_LOCAL)
    return Scope::Local;
  return Scope::Default;
}

Expected<std::unique_ptr<LinkGraph>>
createLinkGraphFromNOSObject(MemoryBufferRef ObjectBuffer,
                             std::shared_ptr<orc::SymbolStringPool> SSP) {
  StringRef Data = ObjectBuffer.getBuffer();
  if (Data.size() < sizeof(nos_object_head))
    return make_error<JITLinkError>(
        "Truncated .NOBJ buffer: " + ObjectBuffer.getBufferIdentifier());

  uint64_t Magic = support::endian::read64le(Data.data());
  uint64_t Format = support::endian::read64le(Data.data() + 8);
  uint64_t Kind = support::endian::read64le(Data.data() + 16);
  uint64_t Machine = support::endian::read64le(Data.data() + 24);

  if (Magic != NOS_MAGIC_U64 || Format != NOS_FORMAT || Kind != NOS_KIND_OBJECT)
    return make_error<JITLinkError>(
        "Not a valid 64-bit .NOBJ object: " +
        ObjectBuffer.getBufferIdentifier());

  switch (Machine) {
  case NOS_MACHINE_X86_64:
    return createLinkGraphFromNOSObject_x86_64(ObjectBuffer, std::move(SSP));
  default:
    return make_error<JITLinkError>(
        "Unsupported .NOBJ machine architecture in " +
        ObjectBuffer.getBufferIdentifier());
  }
}

void link_NOS(std::unique_ptr<LinkGraph> G,
              std::unique_ptr<JITLinkContext> Ctx) {
  switch (G->getTargetTriple().getArch()) {
  case Triple::x86_64:
    return link_NOS_x86_64(std::move(G), std::move(Ctx));
  default:
    Ctx->notifyFailed(make_error<JITLinkError>(
        "Unsupported .NOS target architecture: " +
        G->getTargetTriple().getArchName()));
    return;
  }
}

} // end namespace jitlink
} // end namespace llvm
