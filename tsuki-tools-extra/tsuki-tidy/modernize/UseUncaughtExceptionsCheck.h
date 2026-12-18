//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_USEUNCAUGHTEXCEPTIONSCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_USEUNCAUGHTEXCEPTIONSCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::modernize {

/// This check will warn on calls to std::uncaught_exception and replace them
/// with calls to std::uncaught_exceptions, since std::uncaught_exception was
/// deprecated in C++17. In case of macro ID there will be only a warning
/// without fixits.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/modernize/use-uncaught-exceptions.html
class UseUncaughtExceptionsCheck : public TsukiTidyCheck {
public:
  UseUncaughtExceptionsCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus17;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::modernize

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_USEUNCAUGHTEXCEPTIONSCHECK_H
