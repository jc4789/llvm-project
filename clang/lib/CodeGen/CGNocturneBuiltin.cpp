//===--- CGNocturneBuiltin.cpp - Builtins of the Nocturne dialect ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Code for the builtin functions of the Nocturne dialect (clang/docs/
// NocturneDialect.md).
//
//===----------------------------------------------------------------------===//

#include "CodeGenFunction.h"
#include "CodeGenModule.h"
#include "clang/Basic/Builtins.h"
#include "llvm/IR/Intrinsics.h"

using namespace clang;
using namespace CodeGen;

namespace {
struct VectorOpIntrinsics {
  llvm::Intrinsic::ID Signed, Unsigned, Floating, Strict;
};
} // namespace

static std::optional<VectorOpIntrinsics> getVectorOp(unsigned BuiltinID) {
  switch (BuiltinID) {
#define NOCTURNE_VECTOR_OP(Name, Operands, Lanes, Signed, Unsigned, Floating,  \
                           Strict)                                             \
  case Builtin::BInocturne_vector_##Name:                                      \
    return VectorOpIntrinsics{llvm::Intrinsic::Signed,                         \
                              llvm::Intrinsic::Unsigned,                       \
                              llvm::Intrinsic::Floating,                       \
                              llvm::Intrinsic::Strict};
#include "clang/Basic/NocturneVectorOps.def"
  default:
    return std::nullopt;
  }
}

std::optional<RValue>
CodeGenFunction::EmitNocturneBuiltinExpr(unsigned BuiltinID,
                                         const CallExpr *E) {
  switch (BuiltinID) {
  default:
    break;

  case Builtin::BInocturne_trap:
    EmitTrapCall(llvm::Intrinsic::trap);
    return RValue::get(nullptr);

  case Builtin::BInocturne_break:
    EmitTrapCall(llvm::Intrinsic::debugtrap);
    return RValue::get(nullptr);

  case Builtin::BInocturne_return_address: {
    llvm::Function *F =
        CGM.getIntrinsic(llvm::Intrinsic::returnaddress, {CGM.ProgramPtrTy});
    return RValue::get(Builder.CreateCall(F, Builder.getInt32(0)));
  }

  case Builtin::BInocturne_frame_address: {
    llvm::Function *F =
        CGM.getIntrinsic(llvm::Intrinsic::frameaddress, AllocaInt8PtrTy);
    return RValue::get(Builder.CreateCall(F, Builder.getInt32(0)));
  }

  case Builtin::BInocturne_likely:
  case Builtin::BInocturne_unlikely: {
    llvm::Value *Condition = EmitScalarExpr(E->getArg(0));
    // Without optimization nothing reads the expectation.
    if (CGM.getCodeGenOpts().OptimizationLevel == 0)
      return RValue::get(Condition);
    llvm::Function *Expect =
        CGM.getIntrinsic(llvm::Intrinsic::expect, Condition->getType());
    llvm::Value *Expected = llvm::ConstantInt::get(
        Condition->getType(), BuiltinID == Builtin::BInocturne_likely);
    return RValue::get(Builder.CreateCall(Expect, {Condition, Expected}));
  }

  case Builtin::BInocturne_unpredictable:
    // The branch or switch on the call carries the mark
    // (isUnpredictableBuiltin).
    return RValue::get(EmitScalarExpr(E->getArg(0)));

  case Builtin::BInocturne_store_nontemporal: {
    QualType ValueType = E->getArg(1)->getType();
    Address Destination = EmitPointerWithAlignment(E->getArg(0));
    llvm::Value *Value = EmitScalarExpr(E->getArg(1));
    LValue Object = MakeAddrLValue(Destination, ValueType);
    Object.setNontemporal(true);
    EmitStoreOfScalar(Value, Object, /*isInit=*/false);
    return RValue::get(nullptr);
  }
  }

  std::optional<VectorOpIntrinsics> Op = getVectorOp(BuiltinID);
  if (!Op)
    return std::nullopt;

  QualType Lane = E->getType();
  if (const auto *Vector = Lane->getAs<VectorType>())
    Lane = Vector->getElementType();
  SmallVector<llvm::Value *, 4> Operands;
  for (const Expr *Argument : E->arguments())
    Operands.push_back(EmitScalarExpr(Argument));
  llvm::Type *Type = Operands[0]->getType();

  if (Lane->isFloatingType()) {
    if (Builder.getIsFPConstrained() &&
        Op->Strict != llvm::Intrinsic::not_intrinsic) {
      CodeGenFunction::CGFPOptionsRAII Options(*this, E);
      return RValue::get(Builder.CreateConstrainedFPCall(
          CGM.getIntrinsic(Op->Strict, Type), Operands));
    }
    return RValue::get(
        Builder.CreateCall(CGM.getIntrinsic(Op->Floating, Type), Operands));
  }

  llvm::Intrinsic::ID ID =
      Lane->isUnsignedIntegerOrEnumerationType() ? Op->Unsigned : Op->Signed;
  // llvm.abs: the most negative value's result is that value, not poison.
  if (ID == llvm::Intrinsic::abs)
    Operands.push_back(Builder.getFalse());
  return RValue::get(Builder.CreateCall(CGM.getIntrinsic(ID, Type), Operands));
}

bool CodeGenFunction::isUnpredictableBuiltin(unsigned BuiltinID) {
  return BuiltinID == Builtin::BI__builtin_unpredictable ||
         BuiltinID == Builtin::BInocturne_unpredictable;
}
