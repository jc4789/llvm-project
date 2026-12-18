//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_IDENTIFIERLENGTHCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_IDENTIFIERLENGTHCHECK_H

#include "../TsukiTidyCheck.h"
#include "llvm/Support/Regex.h"

namespace tsuki::tidy::readability {

/// Warns about identifiers names whose length is too short.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/readability/identifier-length.html
class IdentifierLengthCheck : public TsukiTidyCheck {
public:
  IdentifierLengthCheck(StringRef Name, TsukiTidyContext *Context);
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;

private:
  const unsigned MinimumVariableNameLength;
  const unsigned MinimumBindingNameLength;
  const unsigned MinimumLoopCounterNameLength;
  const unsigned MinimumExceptionNameLength;
  const unsigned MinimumParameterNameLength;

  StringRef IgnoredVariableNamesInput;
  llvm::Regex IgnoredVariableNames;

  StringRef IgnoredBindingNamesInput;
  llvm::Regex IgnoredBindingNames;

  StringRef IgnoredLoopCounterNamesInput;
  llvm::Regex IgnoredLoopCounterNames;

  StringRef IgnoredExceptionVariableNamesInput;
  llvm::Regex IgnoredExceptionVariableNames;

  StringRef IgnoredParameterNamesInput;
  llvm::Regex IgnoredParameterNames;

  const unsigned LineCountThreshold;
};

} // namespace tsuki::tidy::readability

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_IDENTIFIERLENGTHCHECK_H
