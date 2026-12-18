//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_CHAINEDCOMPARISONCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_CHAINEDCOMPARISONCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::bugprone {

/// Check detects chained comparison operators that can lead to unintended
/// behavior or logical errors.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/bugprone/chained-comparison.html
class ChainedComparisonCheck : public TsukiTidyCheck {
public:
  ChainedComparisonCheck(StringRef Name, TsukiTidyContext *Context);
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  std::optional<TraversalKind> getCheckTraversalKind() const override {
    return TK_IgnoreUnlessSpelledInSource;
  }

private:
  const bool IgnoreMacros;
};

} // namespace tsuki::tidy::bugprone

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_CHAINEDCOMPARISONCHECK_H
