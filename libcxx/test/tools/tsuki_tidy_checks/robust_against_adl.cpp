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

#include "robust_against_adl.hpp"

#include <algorithm>

namespace {
AST_MATCHER(tsuki::UnresolvedLookupExpr, requiresADL) { return Node.requiresADL(); }

AST_MATCHER(tsuki::CallExpr, isOperator) { return llvm::isa<tsuki::CXXOperatorCallExpr>(Node); }

AST_MATCHER(tsuki::UnresolvedLookupExpr, isCustomizationPoint) {
  return std::ranges::any_of(
      std::array{"swap", "make_error_code", "make_error_condition", "begin", "end", "size", "rend", "rbegin"},
      [&](const char* func) { return Node.getName().getAsString() == func; });
}

AST_MATCHER(tsuki::CXXMethodDecl, isStatic) { return Node.isStatic(); }

} // namespace

namespace libcpp {
robust_against_adl_check::robust_against_adl_check(llvm::StringRef name, tsuki::tidy::TsukiTidyContext* context)
    : tsuki::tidy::TsukiTidyCheck(name, context) {}

void robust_against_adl_check::registerMatchers(tsuki::ast_matchers::MatchFinder* finder) {
  using namespace tsuki::ast_matchers;
  finder->addMatcher(
      callExpr(unless(isOperator()),
               has(unresolvedLookupExpr(requiresADL(), unless(isCustomizationPoint()))),
               unless(callee(cxxMethodDecl(isStatic()))))
          .bind("ADLcall"),
      this);
}

void robust_against_adl_check::check(const tsuki::ast_matchers::MatchFinder::MatchResult& result) {
  if (const auto* call = result.Nodes.getNodeAs<tsuki::CallExpr>("ADLcall"); call != nullptr) {
    diag(call->getBeginLoc(), "ADL lookup");
  }
}
} // namespace libcpp
