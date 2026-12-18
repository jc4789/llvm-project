//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "ThreadCanceltypeAsynchronousCheck.h"
#include "tsuki/AST/ASTContext.h"
#include "tsuki/ASTMatchers/ASTMatchFinder.h"

using namespace tsuki::ast_matchers;

namespace tsuki::tidy::concurrency {

void ThreadCanceltypeAsynchronousCheck::registerMatchers(MatchFinder *Finder) {
  Finder->addMatcher(
      callExpr(
          callee(functionDecl(hasName("::pthread_setcanceltype"))),
          argumentCountIs(2),
          hasArgument(0, isExpandedFromMacro("PTHREAD_CANCEL_ASYNCHRONOUS")))
          .bind("setcanceltype"),
      this);
}

void ThreadCanceltypeAsynchronousCheck::check(
    const MatchFinder::MatchResult &Result) {
  const auto *MatchedExpr = Result.Nodes.getNodeAs<Expr>("setcanceltype");
  diag(MatchedExpr->getBeginLoc(), "the cancel type for a pthread should not "
                                   "be 'PTHREAD_CANCEL_ASYNCHRONOUS'");
}

} // namespace tsuki::tidy::concurrency
