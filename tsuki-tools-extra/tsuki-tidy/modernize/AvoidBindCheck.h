//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_AVOIDBINDCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_AVOIDBINDCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::modernize {

/// Replace simple uses of std::bind with a lambda.
///
/// FIXME: Add support for function references and member function references.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/modernize/avoid-bind.html
class AvoidBindCheck : public TsukiTidyCheck {
public:
  AvoidBindCheck(StringRef Name, TsukiTidyContext *Context);
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus14;
  }
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;

private:
  bool PermissiveParameterList = false;
};
} // namespace tsuki::tidy::modernize

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_AVOIDBINDCHECK_H
