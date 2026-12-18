//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_CPPCOREGUIDELINES_USEENUMCLASSCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_CPPCOREGUIDELINES_USEENUMCLASSCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::cppcoreguidelines {

/// Finds unscoped (non-class) enum declarations and suggests using enum class
/// instead.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/cppcoreguidelines/use-enum-class.html
class UseEnumClassCheck : public TsukiTidyCheck {
public:
  UseEnumClassCheck(StringRef Name, TsukiTidyContext *Context);
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus11;
  }
  std::optional<TraversalKind> getCheckTraversalKind() const override {
    return TraversalKind::TK_IgnoreUnlessSpelledInSource;
  }

private:
  const bool IgnoreUnscopedEnumsInClasses;
  const bool IgnoreMacros;
};

} // namespace tsuki::tidy::cppcoreguidelines

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_CPPCOREGUIDELINES_USEENUMCLASSCHECK_H
