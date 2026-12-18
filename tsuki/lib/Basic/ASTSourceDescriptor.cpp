//===- ASTSourceDescriptor.cpp -------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
/// Defines the tsuki::ASTSourceDescriptor class, which abstracts tsuki modules
/// and precompiled header files
//
//===----------------------------------------------------------------------===//

#include "tsuki/Basic/ASTSourceDescriptor.h"

namespace tsuki {

ASTSourceDescriptor::ASTSourceDescriptor(Module &M)
    : Signature(M.Signature), TsukiModule(&M) {
  if (M.Directory)
    Path = M.Directory->getName();
  if (auto FileKey = M.getASTFileName())
    ASTFile = FileKey->str();
}

std::string ASTSourceDescriptor::getModuleName() const {
  if (TsukiModule)
    return TsukiModule->Name;
  else
    return std::string(PCHModuleName);
}

} // namespace tsuki
