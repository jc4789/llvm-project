//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PORTABILITY_NOASSEMBLERCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PORTABILITY_NOASSEMBLERCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::portability {

/// Find assembler statements. No fix is offered.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/portability/no-assembler.html
class NoAssemblerCheck : public TsukiTidyCheck {
public:
  NoAssemblerCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::portability

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PORTABILITY_NOASSEMBLERCHECK_H
