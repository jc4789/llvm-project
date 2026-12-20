//===--- NocturneTypes.cpp - Nocturne の値の型の性質 ----------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "NocturneTypes.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"

using namespace clang;
using namespace CodeGen;

bool nocturne::containsInteger(const ASTContext &Context, QualType Ty) {
  Ty = Ty.getCanonicalType();
  if (const auto *AT = Ty->getAs<AtomicType>())
    return containsInteger(Context, AT->getValueType());
  if (const ConstantArrayType *AT = Context.getAsConstantArrayType(Ty))
    return Context.getTypeSize(AT) != 0 &&
           containsInteger(Context, AT->getElementType());
  if (Context.getAsArrayType(Ty))
    return false;
  if (const auto *CT = Ty->getAs<ComplexType>())
    return containsInteger(Context, CT->getElementType());
  if (const auto *VT = Ty->getAs<VectorType>())
    return containsInteger(Context, VT->getElementType());
  if (const auto *RD = Ty->getAsRecordDecl()) {
    if (!RD->isCompleteDefinition())
      return false;
    if (const auto *CXXRD = dyn_cast<CXXRecordDecl>(RD)) {
      if (CXXRD->isDynamicClass())
        return true;
      for (const CXXBaseSpecifier &Base : CXXRD->bases())
        if (containsInteger(Context, Base.getType()))
          return true;
    }
    for (const FieldDecl *FD : RD->fields()) {
      if (FD->isBitField()) {
        if (!FD->isZeroLengthBitField())
          return true;
        continue;
      }
      if (Context.getTypeSize(FD->getType()) != 0 &&
          containsInteger(Context, FD->getType()))
        return true;
    }
    return false;
  }
  return !Ty->isRealFloatingType();
}

bool nocturne::hasNoData(const ASTContext &Context, QualType Ty) {
  Ty = Ty.getCanonicalType();
  if (const auto *AT = Ty->getAs<AtomicType>())
    return hasNoData(Context, AT->getValueType());
  if (const ConstantArrayType *AT = Context.getAsConstantArrayType(Ty))
    return AT->isZeroSize() || hasNoData(Context, AT->getElementType());
  const auto *RD = Ty->getAsRecordDecl();
  if (!RD)
    return false;
  if (const auto *CXXRD = dyn_cast<CXXRecordDecl>(RD)) {
    if (CXXRD->isDynamicClass())
      return false;
    for (const CXXBaseSpecifier &Base : CXXRD->bases())
      if (!hasNoData(Context, Base.getType()))
        return false;
  }
  for (const FieldDecl *FD : RD->fields())
    if (!FD->isUnnamedBitField() && !hasNoData(Context, FD->getType()))
      return false;
  return true;
}
