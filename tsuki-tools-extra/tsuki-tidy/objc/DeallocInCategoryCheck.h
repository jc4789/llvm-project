//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_OBJC_DEALLOCINCATEGORYCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_OBJC_DEALLOCINCATEGORYCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::objc {

/// Finds implementations of -dealloc in Objective-C categories. The category
/// implementation will override any dealloc in the class implementation,
/// potentially causing issues.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/objc/dealloc-in-category.html
class DeallocInCategoryCheck final : public TsukiTidyCheck {
public:
  DeallocInCategoryCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.ObjC;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::objc

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_OBJC_DEALLOCINCATEGORYCHECK_H
