//=--- ComparePointerToMemberVirtualFunctionCheck.h - tsuki-tidy --*- C++ -*-=//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_COMPAREPOINTERTOMEMBERVIRTUALFUNCTIONCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_COMPAREPOINTERTOMEMBERVIRTUALFUNCTIONCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::bugprone {

/// Detects unspecified behavior about equality comparison between pointer to
/// member virtual function and anything other than null-pointer-constant.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/bugprone/compare-pointer-to-member-virtual-function.html
class ComparePointerToMemberVirtualFunctionCheck : public TsukiTidyCheck {
public:
  ComparePointerToMemberVirtualFunctionCheck(StringRef Name,
                                             TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}

  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::bugprone

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_COMPAREPOINTERTOMEMBERVIRTUALFUNCTIONCHECK_H
