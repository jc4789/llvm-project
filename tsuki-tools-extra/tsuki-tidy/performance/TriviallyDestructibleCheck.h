//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PERFORMANCE_TRIVIALLYDESTRUCTIBLECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PERFORMANCE_TRIVIALLYDESTRUCTIBLECHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::performance {

/// A check that finds classes that would be trivial if not for the defaulted
/// destructors declared out-of-line:
/// struct A: TrivialClass {
///   ~A();
///   TrivialClass trivial_fields;
/// };
/// A::~A() = default;
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/performance/trivially-destructible.html
class TriviallyDestructibleCheck : public TsukiTidyCheck {
public:
  TriviallyDestructibleCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus11;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::performance

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PERFORMANCE_TRIVIALLYDESTRUCTIBLECHECK_H
