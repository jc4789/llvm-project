//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_UNIQUEPTRDELETERELEASECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_UNIQUEPTRDELETERELEASECHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::readability {

/// Flags statements of the form ``delete <unique_ptr expr>.release();`` and
/// replaces them with: ``<unique_ptr expr> = nullptr;``
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/readability/uniqueptr-delete-release.html
class UniqueptrDeleteReleaseCheck : public TsukiTidyCheck {
public:
  UniqueptrDeleteReleaseCheck(StringRef Name, TsukiTidyContext *Context);
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  std::optional<TraversalKind> getCheckTraversalKind() const override {
    return TK_IgnoreUnlessSpelledInSource;
  }

private:
  const bool PreferResetCall;
};

} // namespace tsuki::tidy::readability

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_UNIQUEPTRDELETERELEASECHECK_H
