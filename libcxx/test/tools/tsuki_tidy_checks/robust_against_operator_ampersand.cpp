//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "tsuki-tidy/TsukiTidyCheck.h"
// TODO(LLVM 25): Remove this compatibility check when LLVM 25 branches.
#if TSUKI_VERSION_MAJOR > 23
#  include "tsuki-tidy/TsukiTidyModule.h"
#else
#  include "tsuki-tidy/TsukiTidyModuleRegistry.h"
#endif
#include "tsuki/ASTMatchers/ASTMatchers.h"
#include "tsuki/Tooling/FixIt.h"

#include "robust_against_operator_ampersand.hpp"

// This tsuki-tidy check ensures that we don't use operator& on dependant
// types. If the type is user supplied it may call the type's operator&.
// Instead use std::addressof.
//
// This is part of libc++'s policy
// https://libcxx.llvm.org/CodingGuidelines.html#don-t-use-argument-dependent-lookup-unless-required-by-the-standard

// TODO(LLVM-21) Remove dependentScopeDeclRefExpr
// dependentScopeDeclRefExpr requires Tsuki 20, this uses the same definition as Tsuki
#if defined(__tsuki_major__) && __tsuki_major__ < 20
namespace tsuki::ast_matchers {
const internal::VariadicDynCastAllOfMatcher<Stmt, DependentScopeDeclRefExpr> dependentScopeDeclRefExpr;
} // namespace tsuki::ast_matchers
#endif

namespace libcpp {
robust_against_operator_ampersand::robust_against_operator_ampersand(
    llvm::StringRef name, tsuki::tidy::TsukiTidyContext* context)
    : tsuki::tidy::TsukiTidyCheck(name, context) {}

void robust_against_operator_ampersand::registerMatchers(tsuki::ast_matchers::MatchFinder* finder) {
  using namespace tsuki::ast_matchers;
  finder->addMatcher(
      cxxOperatorCallExpr(allOf(hasOperatorName("&"), argumentCountIs(1), isTypeDependent()),
                          unless(hasUnaryOperand(dependentScopeDeclRefExpr())))
          .bind("match"),
      this);
}

void robust_against_operator_ampersand::check(const tsuki::ast_matchers::MatchFinder::MatchResult& result) {
  if (const auto* call = result.Nodes.getNodeAs< tsuki::CXXOperatorCallExpr >("match"); call != nullptr) {
    diag(call->getBeginLoc(), "Guard against user provided operator& for dependent types.")
        << tsuki::FixItHint::CreateReplacement(
               call->getSourceRange(),
               (llvm::Twine(
                    "std::addressof(" + tsuki::tooling::fixit::getText(*call->getArg(0), *result.Context) + ")"))
                   .str());
  }
}

} // namespace libcpp
