//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PERFORMANCE_NOINTTOPTRCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PERFORMANCE_NOINTTOPTRCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::performance {

/// Diagnoses every integer to pointer cast.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/performance/no-int-to-ptr.html
class NoIntToPtrCheck : public TsukiTidyCheck {
public:
  NoIntToPtrCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::performance

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PERFORMANCE_NOINTTOPTRCHECK_H
