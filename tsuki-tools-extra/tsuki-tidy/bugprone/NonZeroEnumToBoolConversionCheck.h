//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_NONZEROENUMTOBOOLCONVERSIONCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_NONZEROENUMTOBOOLCONVERSIONCHECK_H

#include "../TsukiTidyCheck.h"
#include <vector>

namespace tsuki::tidy::bugprone {

/// Detect implicit and explicit casts of `enum` type into `bool` where
/// `enum` type doesn't have a zero-value enumerator.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/bugprone/non-zero-enum-to-bool-conversion.html
class NonZeroEnumToBoolConversionCheck : public TsukiTidyCheck {
public:
  NonZeroEnumToBoolConversionCheck(StringRef Name, TsukiTidyContext *Context);
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override;

private:
  const std::vector<StringRef> EnumIgnoreList;
};

} // namespace tsuki::tidy::bugprone

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_NONZEROENUMTOBOOLCONVERSIONCHECK_H
