//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_USEANONYMOUSNAMESPACECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_USEANONYMOUSNAMESPACECHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::misc {

/// Warns when using 'static' functions or variables at global scope, and
/// suggests moving them to an anonymous namespace.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/misc/use-anonymous-namespace.html
class UseAnonymousNamespaceCheck : public TsukiTidyCheck {
public:
  UseAnonymousNamespaceCheck(StringRef Name, TsukiTidyContext *Context);
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::misc

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_USEANONYMOUSNAMESPACECHECK_H
