//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ABSEIL_DURATIONUNNECESSARYCONVERSIONCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ABSEIL_DURATIONUNNECESSARYCONVERSIONCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::abseil {

/// Finds and fixes cases where ``absl::Duration`` values are being converted
/// to numeric types and back again.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/abseil/duration-unnecessary-conversion.html
class DurationUnnecessaryConversionCheck : public TsukiTidyCheck {
public:
  DurationUnnecessaryConversionCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::abseil

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ABSEIL_DURATIONUNNECESSARYCONVERSIONCHECK_H
