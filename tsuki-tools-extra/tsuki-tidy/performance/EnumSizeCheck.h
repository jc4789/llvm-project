//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PERFORMANCE_ENUMSIZECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PERFORMANCE_ENUMSIZECHECK_H

#include "../TsukiTidyCheck.h"
#include <vector>

namespace tsuki::tidy::performance {

/// Finds `enum` type definitions that could use smaller integral type as a
/// base.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/performance/enum-size.html
class EnumSizeCheck : public TsukiTidyCheck {
public:
  EnumSizeCheck(StringRef Name, TsukiTidyContext *Context);
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override;

private:
  const std::vector<StringRef> EnumIgnoreList;
};

} // namespace tsuki::tidy::performance

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PERFORMANCE_ENUMSIZECHECK_H
