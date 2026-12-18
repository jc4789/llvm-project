//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_OBJC_AVOIDNSERRORINITCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_OBJC_AVOIDNSERRORINITCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::objc {

/// Finds usages of -[NSError init]. It is not the proper way of creating
/// NSError. errorWithDomain:code:userInfo: should be used instead.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/objc/avoid-nserror-init.html
class AvoidNSErrorInitCheck : public TsukiTidyCheck {
public:
  AvoidNSErrorInitCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.ObjC;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::objc

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_OBJC_AVOIDNSERRORINITCHECK_H
