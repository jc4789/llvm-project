//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_USEBOOLLITERALSCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_USEBOOLLITERALSCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::modernize {

/// Finds integer literals which are cast to bool.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/modernize/use-bool-literals.html
class UseBoolLiteralsCheck : public TsukiTidyCheck {
public:
  UseBoolLiteralsCheck(StringRef Name, TsukiTidyContext *Context);
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;

private:
  const bool IgnoreMacros;
};

} // namespace tsuki::tidy::modernize

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_USEBOOLLITERALSCHECK_H
