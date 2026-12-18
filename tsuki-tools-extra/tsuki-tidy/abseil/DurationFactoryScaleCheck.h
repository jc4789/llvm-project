//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ABSEIL_DURATIONFACTORYSCALECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ABSEIL_DURATIONFACTORYSCALECHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::abseil {

/// This check finds cases where the incorrect `Duration` factory function is
/// being used by looking for scaling constants inside the factory argument
/// and suggesting a more appropriate factory.  It also looks for the special
/// case of zero and suggests `ZeroDuration()`.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/abseil/duration-factory-scale.html
class DurationFactoryScaleCheck : public TsukiTidyCheck {
public:
  DurationFactoryScaleCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::abseil

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ABSEIL_DURATIONFACTORYSCALECHECK_H
