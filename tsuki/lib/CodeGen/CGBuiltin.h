//===------ CGBuiltin.h - Emit LLVM Code for builtins ---------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_LIB_CODEGEN_CGBUILTIN_H
#define LLVM_TSUKI_LIB_CODEGEN_CGBUILTIN_H

#include "CodeGenFunction.h"

// Many of MSVC builtins are on x64, ARM and AArch64; to avoid repeating code,
// we handle them here.
enum class tsuki::CodeGen::CodeGenFunction::MSVCIntrin {
  BitScanForward,
  BitScanReverse,
  InterlockedAnd,
  InterlockedCompareExchange,
  InterlockedDecrement,
  InterlockedExchange,
  InterlockedExchangeAdd,
  InterlockedExchangeSub,
  InterlockedIncrement,
  InterlockedOr,
  InterlockedXor,
  InterlockedExchangeAdd_acq,
  InterlockedExchangeAdd_rel,
  InterlockedExchangeAdd_nf,
  InterlockedExchange_acq,
  InterlockedExchange_rel,
  InterlockedExchange_nf,
  InterlockedCompareExchange_acq,
  InterlockedCompareExchange_rel,
  InterlockedCompareExchange_nf,
  InterlockedCompareExchange128,
  InterlockedCompareExchange128_acq,
  InterlockedCompareExchange128_rel,
  InterlockedCompareExchange128_nf,
  InterlockedOr_acq,
  InterlockedOr_rel,
  InterlockedOr_nf,
  InterlockedXor_acq,
  InterlockedXor_rel,
  InterlockedXor_nf,
  InterlockedAnd_acq,
  InterlockedAnd_rel,
  InterlockedAnd_nf,
  InterlockedIncrement_acq,
  InterlockedIncrement_rel,
  InterlockedIncrement_nf,
  InterlockedDecrement_acq,
  InterlockedDecrement_rel,
  InterlockedDecrement_nf,
  fastfail,
};

// Emit a simple intrinsic that has N scalar arguments and a return type
// matching the argument type. It is assumed that only the first argument is
// overloaded.
template <unsigned N>
llvm::Value *emitBuiltinWithOneOverloadedType(tsuki::CodeGen::CodeGenFunction &CGF,
                                              const tsuki::CallExpr *E,
                                              unsigned IntrinsicID,
                                              llvm::StringRef Name = "") {
  static_assert(N, "expect non-empty argument");
  tsuki::SmallVector<llvm::Value *, N> Args;
  for (unsigned I = 0; I < N; ++I)
    Args.push_back(CGF.EmitScalarExpr(E->getArg(I)));
  llvm::Function *F = CGF.CGM.getIntrinsic(IntrinsicID, Args[0]->getType());
  return CGF.Builder.CreateCall(F, Args, Name);
}

llvm::Value *emitUnaryMaybeConstrainedFPBuiltin(tsuki::CodeGen::CodeGenFunction &CGF,
                                                const tsuki::CallExpr *E,
                                                unsigned IntrinsicID,
                                                unsigned ConstrainedIntrinsicID);

llvm::Value *EmitToInt(tsuki::CodeGen::CodeGenFunction &CGF, llvm::Value *V,
                       tsuki::QualType T, llvm::IntegerType *IntType);

llvm::Value *EmitFromInt(tsuki::CodeGen::CodeGenFunction &CGF, llvm::Value *V,
                         tsuki::QualType T, llvm::Type *ResultType);

tsuki::CodeGen::Address CheckAtomicAlignment(tsuki::CodeGen::CodeGenFunction &CGF,
                                             const tsuki::CallExpr *E);

llvm::Value *MakeBinaryAtomicValue(tsuki::CodeGen::CodeGenFunction &CGF,
                                   llvm::AtomicRMWInst::BinOp Kind,
                                   const tsuki::CallExpr *E,
                                   llvm::AtomicOrdering Ordering =
                                      llvm::AtomicOrdering::SequentiallyConsistent);

llvm::Value *EmitOverflowIntrinsic(tsuki::CodeGen::CodeGenFunction &CGF,
                                   const llvm::Intrinsic::ID IntrinsicID,
                                   llvm::Value *X,
                                   llvm::Value *Y,
                                   llvm::Value *&Carry);

llvm::Value *MakeAtomicCmpXchgValue(tsuki::CodeGen::CodeGenFunction &CGF,
                                    const tsuki::CallExpr *E, bool ReturnBool,
                                    llvm::AtomicOrdering SuccessOrdering,
                                    llvm::AtomicOrdering FailureOrdering);

#endif
