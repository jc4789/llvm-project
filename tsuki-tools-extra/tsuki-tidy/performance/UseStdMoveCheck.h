//===--- InefficientCopyAssign.h - tsuki-tidy -----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PERFORMANCE_USESTDMOVECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PERFORMANCE_USESTDMOVECHECK_H

#include "../TsukiTidyCheck.h"

#include "tsuki/Analysis/CFG.h"

namespace tsuki::tidy::performance {

class UseStdMoveCheck : public TsukiTidyCheck {
public:
  UseStdMoveCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus11;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;

private:
  llvm::DenseMap<const FunctionDecl *, std::unique_ptr<CFG>> CFGCache;
  const CFG *getCFG(const FunctionDecl *, ASTContext *);
};

} // namespace tsuki::tidy::performance

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PERFORMANCE_USESTDMOVECHECK_H
