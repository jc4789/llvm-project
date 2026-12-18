//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_USESTDBITCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_USESTDBITCHECK_H

#include "../TsukiTidyCheck.h"
#include "../utils/IncludeInserter.h"

namespace tsuki::tidy::modernize {

/// Finds common idioms which can be replaced by standard functions from the
/// <bit> C++20 header.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/modernize/use-std-bit.html
class UseStdBitCheck : public TsukiTidyCheck {
public:
  UseStdBitCheck(StringRef Name, TsukiTidyContext *Context);
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  void registerPPCallbacks(const SourceManager &SM, Preprocessor *PP,
                           Preprocessor *ModuleExpanderPP) override;
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;

  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus20;
  }
  std::optional<TraversalKind> getCheckTraversalKind() const override {
    return TK_IgnoreUnlessSpelledInSource;
  }

private:
  utils::IncludeInserter IncludeInserter;
  const bool HonorIntPromotion;
};

} // namespace tsuki::tidy::modernize

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_USESTDBITCHECK_H
