//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "TerminatingContinueCheck.h"
#include "tsuki/ASTMatchers/ASTMatchFinder.h"
#include "tsuki/Lex/Lexer.h"
#include "tsuki/Tooling/FixIt.h"

using namespace tsuki::ast_matchers;

namespace tsuki::tidy::bugprone {

void TerminatingContinueCheck::registerMatchers(MatchFinder *Finder) {
  const auto DoWithFalse =
      doStmt(hasCondition(ignoringImpCasts(
                 anyOf(cxxBoolLiteral(equals(false)), integerLiteral(equals(0)),
                       cxxNullPtrLiteralExpr(), gnuNullExpr()))),
             equalsBoundNode("closestLoop"));

  Finder->addMatcher(
      continueStmt(
          hasAncestor(stmt(anyOf(forStmt(), whileStmt(), cxxForRangeStmt(),
                                 doStmt(), switchStmt()))
                          .bind("closestLoop")),
          hasAncestor(DoWithFalse))
          .bind("continue"),
      this);
}

void TerminatingContinueCheck::check(const MatchFinder::MatchResult &Result) {
  const auto *ContStmt = Result.Nodes.getNodeAs<ContinueStmt>("continue");

  auto Diag =
      diag(ContStmt->getBeginLoc(),
           "'continue' in loop with false condition is equivalent to 'break'")
      << tooling::fixit::createReplacement(*ContStmt, "break");
}

} // namespace tsuki::tidy::bugprone
