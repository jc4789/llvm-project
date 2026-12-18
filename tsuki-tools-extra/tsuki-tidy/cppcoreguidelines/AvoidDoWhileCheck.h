//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_CPPCOREGUIDELINES_AVOIDDOWHILECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_CPPCOREGUIDELINES_AVOIDDOWHILECHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::cppcoreguidelines {

/// do-while loops are less readable than plan while loops, and can lead to
/// subtle bugs.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/cppcoreguidelines/avoid-do-while.html
class AvoidDoWhileCheck : public TsukiTidyCheck {
public:
  AvoidDoWhileCheck(StringRef Name, TsukiTidyContext *Context);
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;

private:
  bool IgnoreMacros;
};

} // namespace tsuki::tidy::cppcoreguidelines

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_CPPCOREGUIDELINES_AVOIDDOWHILECHECK_H
