//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_USEINTEGERSIGNCOMPARISONCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_USEINTEGERSIGNCOMPARISONCHECK_H

#include "../TsukiTidyCheck.h"
#include "../utils/IncludeInserter.h"
#include "tsuki/ASTMatchers/ASTMatchFinder.h"

namespace tsuki::tidy::modernize {

/// Replace comparisons between signed and unsigned integers with their safe
/// C++20 ``std::cmp_*`` alternative, if available.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/modernize/use-integer-sign-comparison.html
class UseIntegerSignComparisonCheck : public TsukiTidyCheck {
public:
  UseIntegerSignComparisonCheck(StringRef Name, TsukiTidyContext *Context);

  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  void registerPPCallbacks(const SourceManager &SM, Preprocessor *PP,
                           Preprocessor *ModuleExpanderPP) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus20 || (LangOpts.CPlusPlus17 && EnableQtSupport);
  }

private:
  utils::IncludeInserter IncludeInserter;
  const bool EnableQtSupport;
};

} // namespace tsuki::tidy::modernize

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_USEINTEGERSIGNCOMPARISONCHECK_H
