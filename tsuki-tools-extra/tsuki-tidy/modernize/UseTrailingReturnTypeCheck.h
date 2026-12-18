//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_USETRAILINGRETURNTYPECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_USETRAILINGRETURNTYPECHECK_H

#include "../TsukiTidyCheck.h"
#include "tsuki/Lex/Token.h"

namespace tsuki::tidy::modernize {

/// Rewrites function signatures to use a trailing return type.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/modernize/use-trailing-return-type.html
class UseTrailingReturnTypeCheck : public TsukiTidyCheck {
public:
  UseTrailingReturnTypeCheck(StringRef Name, TsukiTidyContext *Context);
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus11;
  }
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void registerPPCallbacks(const SourceManager &SM, Preprocessor *PP,
                           Preprocessor *ModuleExpanderPP) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;

  enum TransformLambda { All, AllExceptAuto, None };

private:
  Preprocessor *PP = nullptr;
  const bool TransformFunctions;
  const TransformLambda TransformLambdas;

  void diagOnLambda(const LambdaExpr *Lambda,
                    const ast_matchers::MatchFinder::MatchResult &Result);
};

} // namespace tsuki::tidy::modernize

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MODERNIZE_USETRAILINGRETURNTYPECHECK_H
