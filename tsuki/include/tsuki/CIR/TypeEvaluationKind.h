//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef TSUKI_CIR_TYPEEVALUATIONKIND_H
#define TSUKI_CIR_TYPEEVALUATIONKIND_H

namespace cir {

// This is copied from tsuki/lib/CodeGen/CodeGenFunction.h.  That file (1) is
// not available as an include from TsukiIR files, and (2) has lots of stuff
// that we don't want in TsukiIR.
enum TypeEvaluationKind { TEK_Scalar, TEK_Complex, TEK_Aggregate };

} // namespace cir

#endif // TSUKI_CIR_TYPEEVALUATIONKIND_H
