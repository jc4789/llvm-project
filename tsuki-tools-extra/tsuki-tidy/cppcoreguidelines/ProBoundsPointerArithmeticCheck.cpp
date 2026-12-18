//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "ProBoundsPointerArithmeticCheck.h"
#include "tsuki/AST/ASTContext.h"
#include "tsuki/ASTMatchers/ASTMatchFinder.h"

using namespace tsuki::ast_matchers;

namespace tsuki::tidy::cppcoreguidelines {

ProBoundsPointerArithmeticCheck::ProBoundsPointerArithmeticCheck(
    StringRef Name, TsukiTidyContext *Context)
    : TsukiTidyCheck(Name, Context),
      AllowIncrementDecrementOperators(
          Options.get("AllowIncrementDecrementOperators", false)) {}

void ProBoundsPointerArithmeticCheck::storeOptions(
    TsukiTidyOptions::OptionMap &Opts) {
  Options.store(Opts, "AllowIncrementDecrementOperators",
                AllowIncrementDecrementOperators);
}

void ProBoundsPointerArithmeticCheck::registerMatchers(MatchFinder *Finder) {
  const auto AllPointerTypes =
      anyOf(hasType(hasUnqualifiedDesugaredType(pointerType())),
            hasType(autoType(
                hasDeducedType(hasUnqualifiedDesugaredType(pointerType())))),
            hasType(decltypeType(hasUnderlyingType(pointerType()))));

  // Flag all operators +, -, +=, -= that result in a pointer
  Finder->addMatcher(
      binaryOperator(
          hasAnyOperatorName("+", "-", "+=", "-="), AllPointerTypes,
          unless(hasLHS(ignoringImpCasts(declRefExpr(to(isImplicit()))))))
          .bind("expr"),
      this);

  // Flag all operators ++, -- that result in a pointer
  if (!AllowIncrementDecrementOperators)
    Finder->addMatcher(
        unaryOperator(hasAnyOperatorName("++", "--"),
                      hasType(hasUnqualifiedDesugaredType(pointerType())),
                      unless(hasUnaryOperand(
                          ignoringImpCasts(declRefExpr(to(isImplicit()))))))
            .bind("expr"),
        this);

  // Array subscript on a pointer (not an array) is also pointer arithmetic
  Finder->addMatcher(
      arraySubscriptExpr(
          hasBase(ignoringImpCasts(
              anyOf(AllPointerTypes,
                    hasType(decayedType(hasDecayedType(pointerType())))))),
          hasIndex(hasType(isInteger())))
          .bind("expr"),
      this);
}

void ProBoundsPointerArithmeticCheck::check(
    const MatchFinder::MatchResult &Result) {
  const auto *MatchedExpr = Result.Nodes.getNodeAs<Expr>("expr");

  diag(MatchedExpr->getExprLoc(), "do not use pointer arithmetic");
}

} // namespace tsuki::tidy::cppcoreguidelines
