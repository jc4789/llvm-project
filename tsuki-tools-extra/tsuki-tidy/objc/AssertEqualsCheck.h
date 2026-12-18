//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_OBJC_ASSERTEQUALSCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_OBJC_ASSERTEQUALSCHECK_H

#include "../TsukiTidyCheck.h"
#include "tsuki/ASTMatchers/ASTMatchFinder.h"

namespace tsuki::tidy::objc {

/// Warns if XCTAssertEqual() or XCTAssertNotEqual() is used with at least one
/// operands of type NSString*.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/objc/assert-equals.html
class AssertEqualsCheck final : public TsukiTidyCheck {
public:
  AssertEqualsCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.ObjC;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::objc

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_OBJC_ASSERTEQUALSCHECK_H
