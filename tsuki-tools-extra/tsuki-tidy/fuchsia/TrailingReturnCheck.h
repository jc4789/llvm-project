//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_FUCHSIA_TRAILINGRETURNCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_FUCHSIA_TRAILINGRETURNCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::fuchsia {

/// Functions that have trailing returns are disallowed, except for those
/// using decltype specifiers and lambda with otherwise unutterable
/// return types.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/fuchsia/trailing-return.html
class TrailingReturnCheck : public TsukiTidyCheck {
public:
  TrailingReturnCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus11;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::fuchsia

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_FUCHSIA_TRAILINGRETURNCHECK_H
