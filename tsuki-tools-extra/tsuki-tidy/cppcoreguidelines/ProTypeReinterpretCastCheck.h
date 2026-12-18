//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_CPPCOREGUIDELINES_PROTYPEREINTERPRETCASTCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_CPPCOREGUIDELINES_PROTYPEREINTERPRETCASTCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::cppcoreguidelines {

/// Flags all occurrences of reinterpret_cast
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/cppcoreguidelines/pro-type-reinterpret-cast.html
class ProTypeReinterpretCastCheck : public TsukiTidyCheck {
public:
  ProTypeReinterpretCastCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::cppcoreguidelines

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_CPPCOREGUIDELINES_PROTYPEREINTERPRETCASTCHECK_H
