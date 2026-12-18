//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ABSEIL_TIMESUBTRACTIONCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ABSEIL_TIMESUBTRACTIONCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::abseil {

/// Finds and fixes `absl::Time` subtraction expressions to do subtraction
/// in the time domain instead of the numeric domain.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/abseil/time-subtraction.html
class TimeSubtractionCheck : public TsukiTidyCheck {
public:
  TimeSubtractionCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;

private:
  void emitDiagnostic(const Expr *Node, StringRef Replacement);
};

} // namespace tsuki::tidy::abseil

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ABSEIL_TIMESUBTRACTIONCHECK_H
