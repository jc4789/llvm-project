//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_MISLEADINGIDENTIFIERCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_MISLEADINGIDENTIFIERCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::misc {

/// Finds identifiers that contain Unicode characters with right-to-left
/// direction, which can be confusing as they may change the understanding of a
/// whole statement line.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/misc/misleading-identifier.html
class MisleadingIdentifierCheck : public TsukiTidyCheck {
public:
  MisleadingIdentifierCheck(StringRef Name, TsukiTidyContext *Context);
  ~MisleadingIdentifierCheck() override;

  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::misc

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_MISLEADINGIDENTIFIERCHECK_H
