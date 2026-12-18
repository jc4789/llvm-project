//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_LINUXKERNEL_MUSTCHECKERRSCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_LINUXKERNEL_MUSTCHECKERRSCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::linuxkernel {

/// Checks Linux kernel code to see if it uses the results from the functions in
/// linux/err.h. Also checks to see if code uses the results from functions that
/// directly return a value from one of these error functions.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/linuxkernel/must-check-errs.html
class MustCheckErrsCheck : public TsukiTidyCheck {
public:
  MustCheckErrsCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::linuxkernel

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_LINUXKERNEL_MUSTCHECKERRSCHECK_H
