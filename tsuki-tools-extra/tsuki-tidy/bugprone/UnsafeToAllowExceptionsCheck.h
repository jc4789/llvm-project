//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_UNSAFETOALLOWEXCEPTIONSCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_UNSAFETOALLOWEXCEPTIONSCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::bugprone {

/// Finds functions where throwing exceptions is unsafe but the function is
/// still marked as potentially throwing.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/bugprone/unsafe-to-allow-exceptions.html
class UnsafeToAllowExceptionsCheck : public TsukiTidyCheck {
public:
  UnsafeToAllowExceptionsCheck(StringRef Name, TsukiTidyContext *Context);
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus && LangOpts.CXXExceptions;
  }
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;

private:
  std::vector<StringRef> CheckedSwapFunctions;
};

} // namespace tsuki::tidy::bugprone

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_UNSAFETOALLOWEXCEPTIONSCHECK_H
