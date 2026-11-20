//===-------------- NOS.cpp - JIT linker function for .NOS ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS のオブジェクトを、スライスのマシンでマシンごとの JIT リンクに分ける。
//
//===----------------------------------------------------------------------===//

#include "llvm/ExecutionEngine/JITLink/NOS.h"

#include "llvm/ExecutionEngine/JITLink/NOS_x86_64.h"
#include "llvm/Object/NOS.h"

using namespace llvm;
using namespace llvm::jitlink;

Expected<std::unique_ptr<LinkGraph>>
jitlink::createLinkGraphFromNOSObject(
    MemoryBufferRef ObjectBuffer, std::shared_ptr<orc::SymbolStringPool> SSP) {
  Expected<object::NOSFile> File = object::NOSFile::create(ObjectBuffer);
  if (!File)
    return File.takeError();
  if (File->kind() != NOS_KIND_OBJECT)
    return make_error<JITLinkError>(ObjectBuffer.getBufferIdentifier() +
                                    "：.NOS のオブジェクトではない");
  uint32_t Machine = File->slice(0).machine;
  switch (static_cast<nos_machine>(Machine)) {
  case NOS_MACHINE_X86_64:
    return createLinkGraphFromNOSObject_x86_64(ObjectBuffer, std::move(SSP));
  }
  return make_error<JITLinkError>(ObjectBuffer.getBufferIdentifier() +
                                  "：マシン " + Twine(Machine) +
                                  " の .NOS のオブジェクトはリンクできない");
}

void jitlink::link_NOS(std::unique_ptr<LinkGraph> G,
                       std::unique_ptr<JITLinkContext> Ctx) {
  switch (G->getTargetTriple().getArch()) {
  case Triple::x86_64:
    link_NOS_x86_64(std::move(G), std::move(Ctx));
    return;
  default:
    Ctx->notifyFailed(make_error<JITLinkError>(
        G->getName() + "：アーキテクチャー " +
        G->getTargetTriple().getArchName() + " の .NOS はリンクできない"));
    return;
  }
}
