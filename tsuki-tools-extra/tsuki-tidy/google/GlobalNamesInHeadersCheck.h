//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_GOOGLE_GLOBALNAMESINHEADERSCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_GOOGLE_GLOBALNAMESINHEADERSCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::google::readability {

/// Flag global namespace pollution in header files.
/// Right now it only triggers on using declarations and directives.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/google/global-names-in-headers.html
class GlobalNamesInHeadersCheck : public TsukiTidyCheck {
public:
  GlobalNamesInHeadersCheck(StringRef Name, TsukiTidyContext *Context);
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::google::readability

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_GOOGLE_GLOBALNAMESINHEADERSCHECK_H
