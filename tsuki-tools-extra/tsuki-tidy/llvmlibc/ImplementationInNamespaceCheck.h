//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_LLVMLIBC_IMPLEMENTATIONINNAMESPACECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_LLVMLIBC_IMPLEMENTATIONINNAMESPACECHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::llvm_libc {

/// Checks all llvm-libc implementation is within the correct namespace.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/llvmlibc/implementation-in-namespace.html
class ImplementationInNamespaceCheck : public TsukiTidyCheck {
public:
  ImplementationInNamespaceCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}

  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::llvm_libc

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_LLVMLIBC_IMPLEMENTATIONINNAMESPACECHECK_H
