//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ALTERA_SINGLEWORKITEMBARRIERCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ALTERA_SINGLEWORKITEMBARRIERCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::altera {

/// Detects OpenCL kernel functions that call a barrier but do not call an
/// ID-function function. These functions will be treated as single work-item
/// kernels, which may be inefficient or cause an error.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/altera/single-work-item-barrier.html
class SingleWorkItemBarrierCheck : public TsukiTidyCheck {
  const unsigned AOCVersion;

public:
  SingleWorkItemBarrierCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context),
        AOCVersion(Options.get("AOCVersion", 1600U)) {}
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
};

} // namespace tsuki::tidy::altera

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ALTERA_SINGLEWORKITEMBARRIERCHECK_H
