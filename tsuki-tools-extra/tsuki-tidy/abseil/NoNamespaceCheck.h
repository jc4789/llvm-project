//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ABSEIL_NONAMESPACECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ABSEIL_NONAMESPACECHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::abseil {

/// This check ensures users don't open namespace absl, as that violates
/// Abseil's compatibility guidelines.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/abseil/no-namespace.html
class NoNamespaceCheck : public TsukiTidyCheck {
public:
  NoNamespaceCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::abseil

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ABSEIL_NONAMESPACECHECK_H
