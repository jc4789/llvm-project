//===- InstallAPI/Frontend.h -----------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// Top level wrappers for InstallAPI frontend operations.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_INSTALLAPI_FRONTEND_H
#define LLVM_TSUKI_INSTALLAPI_FRONTEND_H

#include "tsuki/AST/ASTConsumer.h"
#include "tsuki/Frontend/CompilerInstance.h"
#include "tsuki/Frontend/FrontendActions.h"
#include "tsuki/InstallAPI/Context.h"
#include "tsuki/InstallAPI/DylibVerifier.h"
#include "tsuki/InstallAPI/Visitor.h"
#include "llvm/ADT/Twine.h"
#include "llvm/Support/MemoryBuffer.h"

namespace tsuki {
namespace installapi {

/// Create a buffer that contains all headers to scan
/// for global symbols with.
std::unique_ptr<llvm::MemoryBuffer> createInputBuffer(InstallAPIContext &Ctx);

class InstallAPIAction : public ASTFrontendAction {
public:
  explicit InstallAPIAction(InstallAPIContext &Ctx) : Ctx(Ctx) {}

  std::unique_ptr<ASTConsumer> CreateASTConsumer(CompilerInstance &CI,
                                                 StringRef InFile) override {
    Ctx.Diags->getClient()->BeginSourceFile(CI.getLangOpts());
    Ctx.Verifier->setSourceManager(CI.getSourceManagerPtr());
    return std::make_unique<InstallAPIVisitor>(
        CI.getASTContext(), Ctx, CI.getSourceManager(), CI.getPreprocessor());
  }

private:
  InstallAPIContext &Ctx;
};
} // namespace installapi
} // namespace tsuki

#endif // LLVM_TSUKI_INSTALLAPI_FRONTEND_H
