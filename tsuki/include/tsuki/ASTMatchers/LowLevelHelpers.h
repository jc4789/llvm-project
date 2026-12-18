//===- LowLevelHelpers.h - helpers with pure AST interface ---- *- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
// Collects a number of helpers that are used by matchers, but can be reused
// outside of them, e.g. when corresponding matchers cannot be used due to
// performance constraints.
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_ASTMATCHERS_LOWLEVELHELPERS_H
#define LLVM_TSUKI_ASTMATCHERS_LOWLEVELHELPERS_H

#include "tsuki/AST/Expr.h"
#include "tsuki/AST/ExprCXX.h"
#include "tsuki/AST/Type.h"
#include "llvm/ADT/STLFunctionalExtras.h"

namespace tsuki {
namespace ast_matchers {

void matchEachArgumentWithParamType(
    const CallExpr &Node,
    llvm::function_ref<void(QualType /*Param*/, const Expr * /*Arg*/)>
        OnParamAndArg);

void matchEachArgumentWithParamType(
    const CXXConstructExpr &Node,
    llvm::function_ref<void(QualType /*Param*/, const Expr * /*Arg*/)>
        OnParamAndArg);

} // namespace ast_matchers
} // namespace tsuki

#endif
