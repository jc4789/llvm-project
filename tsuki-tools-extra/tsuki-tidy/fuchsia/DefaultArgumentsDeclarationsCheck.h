//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_FUCHSIA_DEFAULTARGUMENTSDECLARATIONSCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_FUCHSIA_DEFAULTARGUMENTSDECLARATIONSCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::fuchsia {

/// Default parameters are not allowed in declared functions.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/fuchsia/default-arguments-declarations.html
class DefaultArgumentsDeclarationsCheck : public TsukiTidyCheck {
public:
  DefaultArgumentsDeclarationsCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::fuchsia

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_FUCHSIA_DEFAULTARGUMENTSDECLARATIONSCHECK_H
