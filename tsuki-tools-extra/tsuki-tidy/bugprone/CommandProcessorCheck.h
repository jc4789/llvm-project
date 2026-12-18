//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_COMMANDPROCESSORCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_COMMANDPROCESSORCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::bugprone {

/// Execution of a command processor can lead to security vulnerabilities,
/// and is generally not required. Instead, prefer to launch executables
/// directly via mechanisms that give you more control over what executable is
/// actually launched.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/bugprone/command-processor.html
class CommandProcessorCheck : public TsukiTidyCheck {
public:
  CommandProcessorCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::bugprone

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_COMMANDPROCESSORCHECK_H
