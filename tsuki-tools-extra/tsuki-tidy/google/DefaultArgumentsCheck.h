//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_GOOGLE_DEFAULTARGUMENTSCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_GOOGLE_DEFAULTARGUMENTSCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::google {

/// Checks that default parameters are not given for virtual methods.
///
/// See https://google.github.io/styleguide/cppguide.html#Default_Arguments
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/google/default-arguments.html
class DefaultArgumentsCheck : public TsukiTidyCheck {
public:
  DefaultArgumentsCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::google

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_GOOGLE_DEFAULTARGUMENTSCHECK_H
