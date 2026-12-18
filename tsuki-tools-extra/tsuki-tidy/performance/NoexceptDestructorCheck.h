//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PERFORMANCE_NOEXCEPTDESTRUCTORCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PERFORMANCE_NOEXCEPTDESTRUCTORCHECK_H

#include "../TsukiTidyCheck.h"
#include "NoexceptFunctionBaseCheck.h"

namespace tsuki::tidy::performance {

/// The check flags destructors not marked with `noexcept` or marked
/// with `noexcept(expr)` where `expr` evaluates to `false`
/// (but is not a `false` literal itself).
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/performance/noexcept-destructor.html
class NoexceptDestructorCheck : public NoexceptFunctionBaseCheck {
public:
  using NoexceptFunctionBaseCheck::NoexceptFunctionBaseCheck;

  void registerMatchers(ast_matchers::MatchFinder *Finder) override;

private:
  DiagnosticBuilder reportMissingNoexcept(const FunctionDecl *FuncDecl) final;
  void reportNoexceptEvaluatedToFalse(const FunctionDecl *FuncDecl,
                                      const Expr *NoexceptExpr) final;
};

} // namespace tsuki::tidy::performance

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PERFORMANCE_NOEXCEPTDESTRUCTORCHECK_H
