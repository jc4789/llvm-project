//===- ASTSourceDescriptor.h -----------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
/// \file
/// Defines the tsuki::ASTSourceDescriptor class, which abstracts tsuki modules
/// and precompiled header files
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_BASIC_ASTSOURCEDESCRIPTOR_H
#define LLVM_TSUKI_BASIC_ASTSOURCEDESCRIPTOR_H

#include "tsuki/Basic/Module.h"
#include "llvm/ADT/StringRef.h"
#include <string>
#include <utility>

namespace tsuki {

/// Abstracts tsuki modules and precompiled header files and holds
/// everything needed to generate debug info for an imported module
/// or PCH.
class ASTSourceDescriptor {
  StringRef PCHModuleName;
  StringRef Path;
  StringRef ASTFile;
  ASTFileSignature Signature;
  Module *TsukiModule = nullptr;

public:
  ASTSourceDescriptor() = default;
  ASTSourceDescriptor(StringRef Name, StringRef Path, StringRef ASTFile,
                      ASTFileSignature Signature)
      : PCHModuleName(std::move(Name)), Path(std::move(Path)),
        ASTFile(std::move(ASTFile)), Signature(Signature) {}
  ASTSourceDescriptor(Module &M);

  std::string getModuleName() const;
  StringRef getPath() const { return Path; }
  StringRef getASTFile() const { return ASTFile; }
  ASTFileSignature getSignature() const { return Signature; }
  Module *getModuleOrNull() const { return TsukiModule; }
};

} // namespace tsuki

#endif // LLVM_TSUKI_BASIC_ASTSOURCEDESCRIPTOR_H
