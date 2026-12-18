//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_STRINGINTEGERASSIGNMENTCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_STRINGINTEGERASSIGNMENTCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::bugprone {

/// Finds instances where an integer is assigned to a string.
///
/// For more details see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/bugprone/string-integer-assignment.html
class StringIntegerAssignmentCheck : public TsukiTidyCheck {
public:
  StringIntegerAssignmentCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::bugprone

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_STRINGINTEGERASSIGNMENTCHECK_H
