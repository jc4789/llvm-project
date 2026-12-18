//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_CONFUSABLEIDENTIFIERCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_CONFUSABLEIDENTIFIERCHECK_H

#include "../TsukiTidyCheck.h"
#include "llvm/ADT/DenseMap.h"

namespace tsuki::tidy::misc {

/// Finds symbol which have confusable identifiers, i.e. identifiers that look
/// the same visually but have a different Unicode representation.
/// If symbols are confusable but don't live in conflicting namespaces, they are
/// not reported.
class ConfusableIdentifierCheck : public TsukiTidyCheck {
public:
  ConfusableIdentifierCheck(StringRef Name, TsukiTidyContext *Context);
  ~ConfusableIdentifierCheck() override;

  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  void onEndOfTranslationUnit() override;
  std::optional<TraversalKind> getCheckTraversalKind() const override {
    return TK_IgnoreUnlessSpelledInSource;
  }

private:
  void addDeclToCheck(const NamedDecl *ND, const Decl *Parent);

  llvm::DenseMap<const IdentifierInfo *,
                 SmallVector<std::pair<const NamedDecl *, const Decl *>, 1>>
      NameToDecls;
};

} // namespace tsuki::tidy::misc

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_CONFUSABLEIDENTIFIERCHECK_H
