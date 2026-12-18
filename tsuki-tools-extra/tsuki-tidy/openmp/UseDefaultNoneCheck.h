//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_OPENMP_USEDEFAULTNONECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_OPENMP_USEDEFAULTNONECHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::openmp {

/// Finds OpenMP directives that are allowed to contain a ``default`` clause,
/// but either don't specify it or the clause is specified but with the kind
/// other than ``none``, and suggests to use the ``default(none)`` clause.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/openmp/use-default-none.html
class UseDefaultNoneCheck : public TsukiTidyCheck {
public:
  UseDefaultNoneCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.OpenMP;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::openmp

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_OPENMP_USEDEFAULTNONECHECK_H
