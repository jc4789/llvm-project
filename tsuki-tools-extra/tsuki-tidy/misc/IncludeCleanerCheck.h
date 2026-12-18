//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_INCLUDECLEANERCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_INCLUDECLEANERCHECK_H

#include "../TsukiTidyCheck.h"
#include "../TsukiTidyDiagnosticConsumer.h"
#include "../TsukiTidyOptions.h"
#include "tsuki-include-cleaner/Record.h"
#include "tsuki-include-cleaner/Types.h"
#include "tsuki/ASTMatchers/ASTMatchFinder.h"
#include "tsuki/Basic/LLVM.h"
#include "tsuki/Basic/SourceLocation.h"
#include "tsuki/Lex/HeaderSearch.h"
#include "tsuki/Lex/Preprocessor.h"
#include "llvm/Support/Regex.h"
#include <vector>

namespace tsuki::tidy::misc {

/// Checks for unused and missing includes. Generates findings only for
/// the main file of a translation unit.
/// Findings correspond to https://tsukid.llvm.org/design/include-cleaner.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/misc/include-cleaner.html
class IncludeCleanerCheck : public TsukiTidyCheck {
public:
  IncludeCleanerCheck(StringRef Name, TsukiTidyContext *Context);
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  void registerPPCallbacks(const SourceManager &SM, Preprocessor *PP,
                           Preprocessor *ModuleExpanderPP) override;
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override;

private:
  include_cleaner::RecordedPP RecordedPreprocessor;
  include_cleaner::PragmaIncludes RecordedPI;
  const Preprocessor *PP = nullptr;
  std::vector<StringRef> IgnoreHeaders;
  // Whether emit only one finding per usage of a symbol.
  const bool DeduplicateFindings;
  // Whether to report unused includes.
  const bool UnusedIncludes;
  // Whether to report missing includes.
  const bool MissingIncludes;
  SmallVector<llvm::Regex> IgnoreHeadersRegex;
  bool shouldIgnore(const include_cleaner::Header &H);
};

} // namespace tsuki::tidy::misc

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_INCLUDECLEANERCHECK_H
