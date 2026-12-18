//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_USEOVERRIDECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_USEOVERRIDECHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::modernize {

/// Use C++11's `override` and remove `virtual` where applicable.
class UseOverrideCheck : public TsukiTidyCheck {
public:
  UseOverrideCheck(StringRef Name, TsukiTidyContext *Context);

  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus11;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;

private:
  const bool IgnoreDestructors;
  const bool IgnoreTemplateInstantiations;
  const bool AllowOverrideAndFinal;
  const bool AllowVirtualAndOverride;
  const StringRef OverrideSpelling;
  const StringRef FinalSpelling;
};

} // namespace tsuki::tidy::modernize

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_USEOVERRIDECHECK_H
