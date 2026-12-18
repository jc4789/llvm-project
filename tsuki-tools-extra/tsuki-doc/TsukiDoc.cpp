//===-- TsukiDoc.cpp - TsukiDoc ---------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the main entry point for the tsuki-doc tool. It runs
// the tsuki-doc mapper on a given set of source code files using a
// FrontendActionFactory.
//
//===----------------------------------------------------------------------===//

#include "TsukiDoc.h"
#include "Mapper.h"
#include "Representation.h"
#include "tsuki/AST/ASTConsumer.h"
#include "tsuki/Frontend/ASTConsumers.h"
#include "tsuki/Frontend/CompilerInstance.h"

namespace tsuki {
namespace doc {

class MapperActionFactory : public tooling::FrontendActionFactory {
public:
  explicit MapperActionFactory(TsukiDocContext CDCtx) : CDCtx(CDCtx) {}
  std::unique_ptr<FrontendAction> create() override;

private:
  TsukiDocContext CDCtx;
};

std::unique_ptr<FrontendAction> MapperActionFactory::create() {
  class TsukiDocAction : public tsuki::ASTFrontendAction {
  public:
    explicit TsukiDocAction(TsukiDocContext CDCtx) : CDCtx(CDCtx) {}

    std::unique_ptr<tsuki::ASTConsumer>
    CreateASTConsumer(tsuki::CompilerInstance &Compiler,
                      llvm::StringRef InFile) override {
      return std::make_unique<MapASTVisitor>(&Compiler.getASTContext(), CDCtx);
    }

  private:
    TsukiDocContext CDCtx;
  };
  return std::make_unique<TsukiDocAction>(CDCtx);
}

std::unique_ptr<tooling::FrontendActionFactory>
newMapperActionFactory(TsukiDocContext CDCtx) {
  return std::make_unique<MapperActionFactory>(CDCtx);
}

} // namespace doc
} // namespace tsuki
