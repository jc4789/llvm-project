//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_LLVM_FORMATVSTRINGCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_LLVM_FORMATVSTRINGCHECK_H

#include "../TsukiTidyCheck.h"
#include <vector>

namespace tsuki::tidy::llvm_check {

/// Validates llvm::formatv format strings against the provided arguments.
///
/// Checks that:
/// - The number of format indices matches the number of arguments.
/// - Every argument is used by the format string.
/// - Automatic and explicit indices are not mixed.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/llvm/formatv-string.html
class FormatvStringCheck : public TsukiTidyCheck {
public:
  FormatvStringCheck(StringRef Name, TsukiTidyContext *Context);
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;

  std::optional<TraversalKind> getCheckTraversalKind() const override {
    return TK_IgnoreUnlessSpelledInSource;
  }

private:
  std::vector<StringRef> Functions;
  const StringRef AdditionalFunctions;
};

} // namespace tsuki::tidy::llvm_check

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_LLVM_FORMATVSTRINGCHECK_H
