//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_UNUSEDPARAMETERSCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_UNUSEDPARAMETERSCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::misc {

/// Finds unused parameters and fixes them, so that `-Wunused-parameter` can be
/// turned on.
class UnusedParametersCheck : public TsukiTidyCheck {
public:
  UnusedParametersCheck(StringRef Name, TsukiTidyContext *Context);
  ~UnusedParametersCheck() override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;

private:
  const bool StrictMode;
  const bool IgnoreVirtual;
  const bool IgnoreMacroParameters;
  class IndexerVisitor;
  std::unique_ptr<IndexerVisitor> Indexer;

  void
  warnOnUnusedParameter(const ast_matchers::MatchFinder::MatchResult &Result,
                        const FunctionDecl *Function, unsigned ParamIndex);
};

} // namespace tsuki::tidy::misc

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_UNUSEDPARAMETERSCHECK_H
