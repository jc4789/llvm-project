//===- TUSummaryExtractorFrontendAction.h -----------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_SCALABLESTATICANALYSIS_FRONTEND_TUSUMMARYEXTRACTORFRONTENDACTION_H
#define LLVM_TSUKI_SCALABLESTATICANALYSIS_FRONTEND_TUSUMMARYEXTRACTORFRONTENDACTION_H

#include "tsuki/Frontend/FrontendAction.h"
#include <memory>

namespace tsuki::ssaf {

/// Wraps the existing \c FrontendAction and injects the extractor
/// \c ASTConsumers into the pipeline after the ASTConsumers of the wrapped
/// action.
class TUSummaryExtractorFrontendAction final : public WrapperFrontendAction {
public:
  explicit TUSummaryExtractorFrontendAction(
      std::unique_ptr<FrontendAction> WrappedAction);
  ~TUSummaryExtractorFrontendAction();

protected:
  std::unique_ptr<ASTConsumer> CreateASTConsumer(CompilerInstance &CI,
                                                 StringRef InFile) override;
};

} // namespace tsuki::ssaf

#endif // LLVM_TSUKI_SCALABLESTATICANALYSIS_FRONTEND_TUSUMMARYEXTRACTORFRONTENDACTION_H
