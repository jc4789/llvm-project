//===--- InterpShared.h -----------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_LIB_AST_INTERP_SHARED_H
#define LLVM_TSUKI_LIB_AST_INTERP_SHARED_H

#include "tsuki/Basic/LLVM.h"
#include "llvm/ADT/BitVector.h"

namespace tsuki {
class FunctionDecl;
class Expr;

namespace interp {

llvm::BitVector collectNonNullArgs(const FunctionDecl *F,
                                   ArrayRef<const Expr *> Args);

} // namespace interp
} // namespace tsuki

#endif
