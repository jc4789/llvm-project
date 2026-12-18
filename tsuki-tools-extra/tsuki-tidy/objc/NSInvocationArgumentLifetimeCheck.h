//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_OBJC_NSINVOCATIONARGUMENTLIFETIMECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_OBJC_NSINVOCATIONARGUMENTLIFETIMECHECK_H

#include "../TsukiTidyCheck.h"
#include "tsuki/Basic/LangStandard.h"

namespace tsuki::tidy::objc {

/// Finds calls to NSInvocation methods under ARC that don't have proper
/// argument object lifetimes.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/objc/nsinvocation-argument-lifetime.html
class NSInvocationArgumentLifetimeCheck : public TsukiTidyCheck {
public:
  NSInvocationArgumentLifetimeCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.ObjC && LangOpts.ObjCAutoRefCount;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::objc

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_OBJC_NSINVOCATIONARGUMENTLIFETIMECHECK_H
