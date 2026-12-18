//===--- SanitizerMetadata.h - Metadata for sanitizers ----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Class which emits metadata consumed by sanitizer instrumentation passes.
//
//===----------------------------------------------------------------------===//
#ifndef LLVM_TSUKI_LIB_CODEGEN_SANITIZERMETADATA_H
#define LLVM_TSUKI_LIB_CODEGEN_SANITIZERMETADATA_H

#include "tsuki/AST/Type.h"
#include "tsuki/Basic/LLVM.h"
#include "tsuki/Basic/Sanitizers.h"
#include "tsuki/Basic/SourceLocation.h"

namespace llvm {
class GlobalVariable;
class Instruction;
} // namespace llvm

namespace tsuki {
class VarDecl;

namespace CodeGen {

class CodeGenModule;

class SanitizerMetadata {
  SanitizerMetadata(const SanitizerMetadata &) = delete;
  void operator=(const SanitizerMetadata &) = delete;

  CodeGenModule &CGM;

public:
  SanitizerMetadata(CodeGenModule &CGM);
  void reportGlobal(llvm::GlobalVariable *GV, const VarDecl &D,
                    bool IsDynInit = false);
  void reportGlobal(llvm::GlobalVariable *GV, SourceLocation Loc,
                    StringRef Name, QualType Ty = {},
                    SanitizerMask NoSanitizeAttrMask = {},
                    bool IsDynInit = false);
  void disableSanitizerForGlobal(llvm::GlobalVariable *GV);
};
} // end namespace CodeGen
} // end namespace tsuki

#endif
