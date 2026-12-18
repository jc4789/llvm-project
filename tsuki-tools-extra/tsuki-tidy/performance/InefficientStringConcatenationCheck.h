//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PERFORMANCE_INEFFICIENTSTRINGCONCATENATIONCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PERFORMANCE_INEFFICIENTSTRINGCONCATENATIONCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::performance {

/// This check is to warn about the performance overhead arising from
/// concatenating strings, using the operator+, instead of operator+=.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/performance/inefficient-string-concatenation.html
class InefficientStringConcatenationCheck : public TsukiTidyCheck {
public:
  InefficientStringConcatenationCheck(StringRef Name,
                                      TsukiTidyContext *Context);
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;

private:
  const bool StrictMode;
};

} // namespace tsuki::tidy::performance

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PERFORMANCE_INEFFICIENTSTRINGCONCATENATIONCHECK_H
