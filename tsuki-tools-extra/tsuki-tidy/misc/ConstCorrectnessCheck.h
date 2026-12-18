//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_CONSTCORRECTNESSCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_CONSTCORRECTNESSCHECK_H

#include "../TsukiTidyCheck.h"
#include "tsuki/Analysis/Analyses/ExprMutationAnalyzer.h"
#include "llvm/ADT/DenseSet.h"

namespace tsuki::tidy::misc {

/// This check warns on variables which could be declared const but are not.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/misc/const-correctness.html
class ConstCorrectnessCheck : public TsukiTidyCheck {
public:
  ConstCorrectnessCheck(StringRef Name, TsukiTidyContext *Context);

  // The rules for C and 'const' are different and incompatible for this check.
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;

private:
  void registerScope(const Stmt *LocalScope, ASTContext *Context);

  bool isMutated(const VarDecl *Variable, const Stmt *Scope,
                 const FunctionDecl *Func, ASTContext *Context);
  using MutationAnalyzer = std::unique_ptr<ExprMutationAnalyzer>;
  llvm::DenseMap<const Stmt *, MutationAnalyzer> ScopesCache;
  llvm::DenseSet<SourceLocation> TemplateDiagnosticsCache;
  ExprMutationAnalyzer::Memoized ParamMutationAnalyzerMemoized;

  const bool AnalyzePointers;
  const bool AnalyzeReferences;
  const bool AnalyzeValues;
  const bool AnalyzeAutoVariables;
  const bool AnalyzeLambdas;
  const bool AnalyzeParameters;

  const bool WarnPointersAsPointers;
  const bool WarnPointersAsValues;

  const bool TransformPointersAsPointers;
  const bool TransformPointersAsValues;
  const bool TransformReferences;
  const bool TransformValues;

  const std::vector<StringRef> AllowedTypes;
};

} // namespace tsuki::tidy::misc

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_CONSTCORRECTNESSCHECK_H
