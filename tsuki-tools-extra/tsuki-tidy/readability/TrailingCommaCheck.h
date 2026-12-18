//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_TRAILINGCOMMACHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_TRAILINGCOMMACHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::readability {

/// Checks for presence or absence of trailing commas in enum definitions
/// and initializer lists.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/readability/trailing-comma.html
class TrailingCommaCheck : public TsukiTidyCheck {
public:
  TrailingCommaCheck(StringRef Name, TsukiTidyContext *Context);
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus || LangOpts.C99;
  }
  std::optional<TraversalKind> getCheckTraversalKind() const override {
    return TK_IgnoreUnlessSpelledInSource;
  }

  enum class CommaPolicyKind { Append, Remove, Ignore };

private:
  const CommaPolicyKind SingleLineCommaPolicy;
  const CommaPolicyKind MultiLineCommaPolicy;

  void checkEnumDecl(const EnumDecl *Enum,
                     const ast_matchers::MatchFinder::MatchResult &Result);
  void checkInitListExpr(const InitListExpr *InitList,
                         const ast_matchers::MatchFinder::MatchResult &Result);

  // Values correspond to %select{initializer list|enum}0 indices
  enum DiagKind { InitList = 0, Enum = 1 };
  void emitDiag(SourceLocation LastLoc, std::optional<Token> Token,
                DiagKind Kind,
                const ast_matchers::MatchFinder::MatchResult &Result,
                CommaPolicyKind Policy);
};

} // namespace tsuki::tidy::readability

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_TRAILINGCOMMACHECK_H
