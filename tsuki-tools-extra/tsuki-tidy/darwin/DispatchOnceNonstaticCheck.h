//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_DARWIN_DISPATCHONCENONSTATICCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_DARWIN_DISPATCHONCENONSTATICCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::darwin {

/// Finds variables of type dispatch_once_t that do not have static or global
/// storage duration, as required by the libdispatch documentation.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/darwin/dispatch-once-nonstatic.html
class DispatchOnceNonstaticCheck : public TsukiTidyCheck {
public:
  DispatchOnceNonstaticCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::darwin

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_DARWIN_DISPATCHONCENONSTATICCHECK_H
