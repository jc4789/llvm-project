//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_GOOGLE_GLOBALVARIABLEDECLARATIONCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_GOOGLE_GLOBALVARIABLEDECLARATIONCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::google::objc {

/// The check for Objective-C global variables and constants naming convention.
/// The declaration should follow the patterns of 'k[A-Z].*' (constants) or
/// 'g[A-Z].*' (variables).
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/google/objc-global-variable-declaration.html
class GlobalVariableDeclarationCheck : public TsukiTidyCheck {
public:
  GlobalVariableDeclarationCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.ObjC;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::google::objc

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_GOOGLE_GLOBALVARIABLEDECLARATIONCHECK_H
