//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_LLVM_PREFERREGISTEROVERUNSIGNEDCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_LLVM_PREFERREGISTEROVERUNSIGNEDCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::llvm_check {

/// Historically, LLVM has used `unsigned` to represent registers. Since then
/// a `Register` object has been introduced for improved type-safety and make
/// the code more explicit.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/llvm/prefer-register-over-unsigned.html
class PreferRegisterOverUnsignedCheck : public TsukiTidyCheck {
public:
  PreferRegisterOverUnsignedCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::llvm_check

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_LLVM_PREFERREGISTEROVERUNSIGNEDCHECK_H
