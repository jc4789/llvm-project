//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_AVOIDRETURNWITHVOIDVALUECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_AVOIDRETURNWITHVOIDVALUECHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::readability {

/// Finds return statements with `void` values used within functions with `void`
/// result types.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/readability/avoid-return-with-void-value.html
class AvoidReturnWithVoidValueCheck : public TsukiTidyCheck {
public:
  AvoidReturnWithVoidValueCheck(StringRef Name, TsukiTidyContext *Context);

  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;

private:
  std::optional<TraversalKind> getCheckTraversalKind() const override {
    return TK_IgnoreUnlessSpelledInSource;
  }
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;

  bool IgnoreMacros;
  bool StrictMode;
};

} // namespace tsuki::tidy::readability

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_AVOIDRETURNWITHVOIDVALUECHECK_H
