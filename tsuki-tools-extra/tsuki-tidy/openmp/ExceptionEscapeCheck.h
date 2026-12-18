//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_OPENMP_EXCEPTIONESCAPECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_OPENMP_EXCEPTIONESCAPECHECK_H

#include "../TsukiTidyCheck.h"
#include "../utils/ExceptionAnalyzer.h"

namespace tsuki::tidy::openmp {

/// Analyzes OpenMP Structured Blocks and checks that no exception escapes
/// out of the Structured Block it was thrown in.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/openmp/exception-escape.html
class ExceptionEscapeCheck : public TsukiTidyCheck {
public:
  ExceptionEscapeCheck(StringRef Name, TsukiTidyContext *Context);
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.OpenMP && LangOpts.CPlusPlus && LangOpts.CXXExceptions;
  }
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;

private:
  StringRef RawIgnoredExceptions;

  utils::ExceptionAnalyzer Tracer;
};

} // namespace tsuki::tidy::openmp

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_OPENMP_EXCEPTIONESCAPECHECK_H
