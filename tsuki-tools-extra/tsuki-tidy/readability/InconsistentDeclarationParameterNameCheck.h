//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_INCONSISTENTDECLARATIONPARAMETERNAMECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_INCONSISTENTDECLARATIONPARAMETERNAMECHECK_H

#include "../TsukiTidyCheck.h"

#include "llvm/ADT/DenseSet.h"

namespace tsuki::tidy::readability {

/// Checks for declarations of functions which differ in parameter names.
///
/// For detailed documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/readability/inconsistent-declaration-parameter-name.html
///
class InconsistentDeclarationParameterNameCheck : public TsukiTidyCheck {
public:
  InconsistentDeclarationParameterNameCheck(StringRef Name,
                                            TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context),
        IgnoreMacros(Options.get("IgnoreMacros", true)),
        Strict(Options.get("Strict", false)) {}

  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  std::optional<TraversalKind> getCheckTraversalKind() const override {
    return TK_IgnoreUnlessSpelledInSource;
  }

private:
  void markRedeclarationsAsVisited(const FunctionDecl *OriginalDeclaration);

  llvm::DenseSet<const FunctionDecl *> VisitedDeclarations;
  const bool IgnoreMacros;
  const bool Strict;
};

} // namespace tsuki::tidy::readability

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_INCONSISTENTDECLARATIONPARAMETERNAMECHECK_H
