//===- NOSAttributes.cpp - .NOS の印を IR で運ぶ名前 ----------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/IR/NOSAttributes.h"
#include "common/nos.h"
#include "llvm/IR/DerivedTypes.h"
#include "llvm/IR/Metadata.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/Endian.h"

using namespace llvm;

std::optional<StringRef> nos::getLibcallLibrary(const Module &M) {
  if (const auto *Name =
          dyn_cast_or_null<MDString>(M.getModuleFlag(LibcallImportsFlag)))
    return Name->getString();
  return std::nullopt;
}

std::optional<StringRef> nos::getImportLibrary(const GlobalValue &GV) {
  const auto *GO = dyn_cast<GlobalObject>(&GV);
  if (!GO || !GO->isDeclarationForLinker())
    return std::nullopt;
  if (std::optional<StringRef> Library = getAttribute(*GO, ImportAttr))
    return Library;
  const auto *F = dyn_cast<Function>(GO);
  if (!F || F->isIntrinsic() || F->hasFnAttribute(ShapeAttr) ||
      !F->getParent())
    return std::nullopt;
  if (const NamedMDNode *DI =
          F->getParent()->getNamedMetadata(DeclaredImportsMetadata)) {
    StringRef SymName = F->getName();
    for (const MDNode *Entry : DI->operands()) {
      if (Entry->getNumOperands() < 2)
        continue;
      const auto *NameMD = dyn_cast<MDString>(Entry->getOperand(0));
      const auto *LibMD = dyn_cast<MDString>(Entry->getOperand(1));
      if (NameMD && LibMD && NameMD->getString() == SymName)
        return LibMD->getString();
    }
  }
  return getLibcallLibrary(*F->getParent());
}

bool nos::isForward(const GlobalValue &GV) {
  const auto *GO = dyn_cast<GlobalObject>(&GV);
  return GO && GO->isDeclaration() && GO->hasDLLExportStorageClass() &&
         getAttribute(*GO, ImportAttr);
}

StringRef nos::getPaths(const Function &F) {
  return F.getFnAttribute(PathsAttr).getValueAsString();
}

static void appendWord(std::string &Out, uint64_t Word) {
  char Bytes[8];
  support::endian::write64le(Bytes, Word);
  Out.append(Bytes, sizeof(Bytes));
}

/// 値一つの語を Out に足す。IR の型から値の種類が決まらなければ false。
static bool appendValue(std::string &Out, nos::ShapeValue Value) {
  auto Word = [&](uint64_t W) { appendWord(Out, W); };
  Type *Ty = Value.Ty;
  if (Ty->isVoidTy()) {
    Word(NOS_SHAPE_VAL_VOID);
    return true;
  }
  if (Ty->isPointerTy()) {
    Word(NOS_SHAPE_VAL_PTR);
    return true;
  }
  if (auto *IT = dyn_cast<IntegerType>(Ty)) {
    // 32 bit 以下の整数は、符号の印で符号のある値と無い値を分ける。
    auto Narrow = [&](uint64_t Signed, uint64_t Unsigned) {
      if (Value.SExt == Value.ZExt)
        return false;
      Word(Value.SExt ? Signed : Unsigned);
      return true;
    };
    switch (IT->getBitWidth()) {
    case 1:
      Word(NOS_SHAPE_VAL_BOOL);
      return true;
    case 8:
      return Narrow(NOS_SHAPE_VAL_S8, NOS_SHAPE_VAL_U8);
    case 16:
      return Narrow(NOS_SHAPE_VAL_S16, NOS_SHAPE_VAL_U16);
    case 32:
      return Narrow(NOS_SHAPE_VAL_S32, NOS_SHAPE_VAL_U32);
    case 64:
      Word(NOS_SHAPE_VAL_I64);
      return true;
    case 128:
      Word(NOS_SHAPE_VAL_I128);
      return true;
    default:
      return false;
    }
  }
  switch (Ty->getTypeID()) {
  case Type::HalfTyID:
    Word(NOS_SHAPE_VAL_F16);
    return true;
  case Type::BFloatTyID:
    Word(NOS_SHAPE_VAL_BF16);
    return true;
  case Type::FloatTyID:
    Word(NOS_SHAPE_VAL_F32);
    return true;
  case Type::DoubleTyID:
    Word(NOS_SHAPE_VAL_F64);
    return true;
  case Type::FP128TyID:
    Word(NOS_SHAPE_VAL_F128);
    return true;
  case Type::FixedVectorTyID: {
    TypeSize Bits = Ty->getPrimitiveSizeInBits();
    if (Bits.getFixedValue() % 8 != 0)
      return false;
    Word(NOS_SHAPE_VAL_VEC);
    Word(Bits.getFixedValue() / 8);
    return true;
  }
  default:
    return false;
  }
}

std::optional<std::string> nos::encodeShape(ShapeValue Result,
                                            ArrayRef<ShapeValue> Params,
                                            bool VarArg) {
  std::string Out;
  appendWord(Out, NOS_SHAPE_FN);
  appendWord(Out, VarArg ? NOS_SHAPE_FN_VARIADIC : 0);
  if (!appendValue(Out, Result))
    return std::nullopt;
  appendWord(Out, Params.size());
  for (ShapeValue Param : Params)
    if (!appendValue(Out, Param))
      return std::nullopt;
  return Out;
}

std::optional<std::string> nos::encodeShape(const Function &F) {
  // 値の渡し方を変える印を持つ引数は、IR の型が値の種類を表さない。
  static constexpr Attribute::AttrKind Indirect[] = {
      Attribute::ByVal,     Attribute::ByRef,       Attribute::StructRet,
      Attribute::InAlloca,  Attribute::Preallocated, Attribute::Nest,
      Attribute::SwiftSelf, Attribute::SwiftError,  Attribute::SwiftAsync};
  AttributeList Attrs = F.getAttributes();
  SmallVector<ShapeValue, 8> Params;
  for (const Argument &Arg : F.args()) {
    for (Attribute::AttrKind Kind : Indirect)
      if (Arg.hasAttribute(Kind))
        return std::nullopt;
    Params.push_back({Arg.getType(), Arg.hasSExtAttr(), Arg.hasZExtAttr()});
  }
  ShapeValue Result{F.getReturnType(),
                    Attrs.hasRetAttr(Attribute::SExt),
                    Attrs.hasRetAttr(Attribute::ZExt)};
  return encodeShape(Result, Params, F.isVarArg());
}
