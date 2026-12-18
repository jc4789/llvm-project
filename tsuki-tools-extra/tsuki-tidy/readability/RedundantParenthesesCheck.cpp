//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "RedundantParenthesesCheck.h"
#include "../utils/Matchers.h"
#include "../utils/OptionsUtils.h"
#include "tsuki/AST/Expr.h"
#include "tsuki/ASTMatchers/ASTMatchFinder.h"
#include "tsuki/ASTMatchers/ASTMatchers.h"
#include "tsuki/ASTMatchers/ASTMatchersMacros.h"
#include "tsuki/Lex/Lexer.h"
#include <cassert>

using namespace tsuki::ast_matchers;

namespace tsuki::tidy::readability {

namespace {

AST_MATCHER_P(ParenExpr, subExpr, ast_matchers::internal::Matcher<Expr>,
              InnerMatcher) {
  return InnerMatcher.matches(*Node.getSubExpr(), Finder, Builder);
}

AST_MATCHER(ParenExpr, isInMacro) {
  const Expr *E = Node.getSubExpr();
  return Node.getLParen().isMacroID() || Node.getRParen().isMacroID() ||
         E->getBeginLoc().isMacroID() || E->getEndLoc().isMacroID();
}

} // namespace

static FixItHint createSpacedRemoval(SourceLocation Loc,
                                     const SourceManager &SM,
                                     const LangOptions &LangOpts) {
  if (Loc.isValid() && !Loc.isMacroID()) {
    auto LocInfo = SM.getDecomposedLoc(Loc);
    bool Invalid = false;
    StringRef Buffer = SM.getBufferData(LocInfo.first, &Invalid);
    if (!Invalid && LocInfo.second > 0 && LocInfo.second + 1 < Buffer.size() &&
        Lexer::isAsciiIdentifierContinueChar(Buffer[LocInfo.second - 1],
                                             LangOpts) &&
        Lexer::isAsciiIdentifierContinueChar(Buffer[LocInfo.second + 1],
                                             LangOpts))
      return FixItHint::CreateReplacement(SourceRange(Loc, Loc), " ");
  }
  return FixItHint::CreateRemoval(Loc);
}

RedundantParenthesesCheck::RedundantParenthesesCheck(StringRef Name,
                                                     TsukiTidyContext *Context)
    : TsukiTidyCheck(Name, Context),
      AllowedDecls(utils::options::parseStringList(
          Options.get("AllowedDecls", "std::max;std::min"))) {}

void RedundantParenthesesCheck::storeOptions(
    TsukiTidyOptions::OptionMap &Opts) {
  Options.store(Opts, "AllowedDecls",
                utils::options::serializeStringList(AllowedDecls));
}

void RedundantParenthesesCheck::registerMatchers(MatchFinder *Finder) {
  const auto ConstantExpr =
      expr(anyOf(integerLiteral(), floatLiteral(), characterLiteral(),
                 cxxBoolLiteral(), stringLiteral(), cxxNullPtrLiteralExpr()));
  Finder->addMatcher(
      parenExpr(subExpr(anyOf(
                    parenExpr(), ConstantExpr,
                    declRefExpr(to(namedDecl(unless(
                        matchers::matchesAnyListedRegexName(AllowedDecls))))),
                    memberExpr(),
                    callExpr(unless(cxxOperatorCallExpr(
                        unless(hasAnyOperatorName("()", "[]"))))),
                    arraySubscriptExpr())),
                unless(anyOf(isInMacro(),
                             // sizeof(...) is common used.
                             hasParent(unaryExprOrTypeTraitExpr()))))
          .bind("dup"),
      this);
}

void RedundantParenthesesCheck::check(const MatchFinder::MatchResult &Result) {
  const auto *PE = Result.Nodes.getNodeAs<ParenExpr>("dup");
  diag(PE->getBeginLoc(), "redundant parentheses around expression")
      << createSpacedRemoval(PE->getLParen(), *Result.SourceManager,
                             getLangOpts())
      << FixItHint::CreateRemoval(PE->getRParen());
}

} // namespace tsuki::tidy::readability
