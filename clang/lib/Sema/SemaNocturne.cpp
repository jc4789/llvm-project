//===------ SemaNocturne.cpp - Semantic analysis of the Nocturne dialect --===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The rules of the Nocturne dialect of C and C++ (clang/docs/
// NocturneDialect.md).
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/SemaNocturne.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/Decl.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/DiagnosticSema.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/Sema/Attr.h"
#include "clang/Sema/Initialization.h"
#include "clang/Sema/ParsedAttr.h"
#include "clang/Sema/Sema.h"
#include "llvm/ADT/SmallBitVector.h"
#include "llvm/ADT/StringSet.h"

using namespace clang;

SemaNocturne::SemaNocturne(Sema &S) : SemaBase(S) {}

//===----------------------------------------------------------------------===//
// Attributes
//===----------------------------------------------------------------------===//

/// The description of the compiler's representation (of kind \p Meaning) of
/// the meaning of \p AL. It keeps the name the attribute was written with,
/// which is the name diagnostics print.
static AttributeCommonInfo meaningOf(const ParsedAttr &AL,
                                     AttributeCommonInfo::Kind Meaning) {
  return AttributeCommonInfo(
      AL.getAttrName(),
      AttributeScopeInfo(AL.getScopeName(), AL.getScopeLoc()), AL.getRange(),
      Meaning, AttributeCommonInfo::Form::Implicit());
}

/// Gives \p D the compiler's representation \p AttrT of an attribute's
/// meaning.
template <typename AttrT>
static void addMeaning(ASTContext &Context, Decl *D, const ParsedAttr &AL,
                       AttributeCommonInfo::Kind Meaning) {
  if (!D->hasAttr<AttrT>())
    D->addAttr(AttrT::CreateImplicit(Context, meaningOf(AL, Meaning)));
}

void SemaNocturne::handleInlineAttr(Decl *D, const ParsedAttr &AL) {
  if (!AL.isArgIdent(0)) {
    Diag(AL.getLoc(), diag::err_attribute_argument_n_type)
        << AL << 1 << AANT_ArgumentIdentifier;
    return;
  }
  const IdentifierLoc *Policy = AL.getArgAsIdent(0);
  bool Always = Policy->getIdentifierInfo()->isStr("always");
  if (!Always && !Policy->getIdentifierInfo()->isStr("never")) {
    Diag(Policy->getLoc(), diag::err_nocturne_inline_policy)
        << Policy->getIdentifierInfo();
    return;
  }
  if (Always && D->hasAttr<OptimizeNoneAttr>()) {
    Diag(AL.getLoc(), diag::err_nocturne_optimize_inline);
    return;
  }
  if (Always ? D->hasAttr<NoInlineAttr>() : D->hasAttr<AlwaysInlineAttr>()) {
    Diag(AL.getLoc(), diag::err_nocturne_inline_conflict);
    return;
  }
  if (Always && D->hasAttr<NakedAttr>()) {
    Diag(AL.getLoc(), diag::err_nocturne_naked_inline);
    return;
  }
  if (Always)
    addMeaning<AlwaysInlineAttr>(getASTContext(), D, AL,
                                 ParsedAttr::AT_AlwaysInline);
  else
    addMeaning<NoInlineAttr>(getASTContext(), D, AL, ParsedAttr::AT_NoInline);
}

void SemaNocturne::handlePackedAttr(Decl *D, const ParsedAttr &AL) {
  addMeaning<PackedAttr>(getASTContext(), D, AL, ParsedAttr::AT_Packed);
}

void SemaNocturne::handleNakedAttr(Decl *D, const ParsedAttr &AL) {
  if (D->hasAttr<AlwaysInlineAttr>()) {
    Diag(AL.getLoc(), diag::err_nocturne_naked_inline);
    return;
  }
  addMeaning<NakedAttr>(getASTContext(), D, AL, ParsedAttr::AT_Naked);
}

void SemaNocturne::handleNoStackGuardAttr(Decl *D, const ParsedAttr &AL) {
  addMeaning<NoStackProtectorAttr>(getASTContext(), D, AL,
                                   ParsedAttr::AT_NoStackProtector);
}

void SemaNocturne::handleReturnsTwiceAttr(Decl *D, const ParsedAttr &AL) {
  addMeaning<ReturnsTwiceAttr>(getASTContext(), D, AL,
                               ParsedAttr::AT_ReturnsTwice);
}

void SemaNocturne::handleOptimizeAttr(Decl *D, const ParsedAttr &AL) {
  if (!AL.isArgIdent(0)) {
    Diag(AL.getLoc(), diag::err_attribute_argument_n_type)
        << AL << 1 << AANT_ArgumentIdentifier;
    return;
  }
  const IdentifierLoc *Level = AL.getArgAsIdent(0);
  if (!Level->getIdentifierInfo()->isStr("none")) {
    Diag(Level->getLoc(), diag::err_nocturne_optimize_level)
        << Level->getIdentifierInfo();
    return;
  }
  if (D->hasAttr<AlwaysInlineAttr>()) {
    Diag(AL.getLoc(), diag::err_nocturne_optimize_inline);
    return;
  }
  // An unoptimized function is expanded in no caller.
  if (!D->hasAttr<OptimizeNoneAttr>())
    addMeaning<OptimizeNoneAttr>(getASTContext(), D, AL,
                                 ParsedAttr::AT_OptimizeNone);
  if (!D->hasAttr<NoInlineAttr>())
    addMeaning<NoInlineAttr>(getASTContext(), D, AL, ParsedAttr::AT_NoInline);
}

void SemaNocturne::handleColdAttr(Decl *D, const ParsedAttr &AL) {
  addMeaning<ColdAttr>(getASTContext(), D, AL, ParsedAttr::AT_Cold);
}

void SemaNocturne::handleFormatAttr(Decl *D, const ParsedAttr &AL) {
  ASTContext &Context = getASTContext();

  StringRef Kind;
  SourceLocation KindLoc;
  if (!SemaRef.checkStringLiteralArgumentAttr(AL, 0, Kind, &KindLoc))
    return;
  if (Kind != "printf" && Kind != "scanf") {
    Diag(KindLoc, diag::err_nocturne_format_kind) << AL;
    return;
  }

  // Parameters are counted from 1; the object of a member function is the
  // first.
  bool HasObject = hasImplicitObjectParameter(D);
  unsigned NumParams = getFunctionOrMethodNumParams(D) + HasObject;

  Expr *StringExpr = AL.getArgAsExpr(1);
  uint32_t StringIndex = 0;
  if (!SemaRef.checkUInt32Argument(AL, StringExpr, StringIndex, 2))
    return;
  if (StringIndex < 1 + HasObject || StringIndex > NumParams) {
    Diag(AL.getLoc(), diag::err_attribute_argument_out_of_bounds)
        << AL << 2 << StringExpr->getSourceRange();
    return;
  }
  unsigned StringParam = StringIndex - 1 - HasObject;
  QualType StringType = getFunctionOrMethodParamType(D, StringParam);
  if (!StringType->isPointerType() ||
      !StringType->castAs<PointerType>()->getPointeeType()->isCharType()) {
    Diag(AL.getLoc(), diag::err_format_attribute_not)
        << StringExpr->getSourceRange()
        << getFunctionOrMethodParamRange(D, StringParam);
    return;
  }

  // The formatted arguments: the variable arguments of a variadic function,
  // or none here (0) where the function receives them as a va_list.
  Expr *FirstExpr = AL.getArgAsExpr(2);
  uint32_t First = 0;
  if (!SemaRef.checkUInt32Argument(AL, FirstExpr, First, 3))
    return;
  if (First != 0 &&
      (!isFunctionOrMethodVariadic(D) || First != NumParams + 1)) {
    Diag(AL.getLoc(), diag::err_attribute_argument_out_of_bounds)
        << AL << 3 << FirstExpr->getSourceRange();
    return;
  }

  if (FormatAttr *Format = SemaRef.mergeFormatAttr(
          D, AL, &Context.Idents.get(Kind), StringIndex, First))
    D->addAttr(Format);
}

Attr *SemaNocturne::handleTailAttr(Stmt *St, const ParsedAttr &AL,
                                   SourceRange Range) {
  ASTContext &Context = getASTContext();
  if (!Context.getTargetInfo().hasMustTail()) {
    Diag(AL.getLoc(), diag::err_nocturne_tail_unavailable) << AL;
    return nullptr;
  }
  // The checks of the call and its emission are the compiler's guaranteed tail
  // call.
  return MustTailAttr::CreateImplicit(
      Context, meaningOf(AL, ParsedAttr::AT_MustTail));
}

//===----------------------------------------------------------------------===//
// Builtin functions
//===----------------------------------------------------------------------===//

namespace {
enum class VectorLanes { Number, Integer, Floating, SignedOrFloating };

struct VectorOp {
  unsigned Operands;
  VectorLanes Lanes;
};
} // namespace

static std::optional<VectorOp> getVectorOp(unsigned BuiltinID) {
  switch (BuiltinID) {
#define NOCTURNE_VECTOR_OP(Name, Operands, Lanes, Signed, Unsigned, Floating,  \
                           Strict)                                             \
  case Builtin::BInocturne_vector_##Name:                                      \
    return VectorOp{Operands, VectorLanes::Lanes};
#include "clang/Basic/NocturneVectorOps.def"
  default:
    return std::nullopt;
  }
}

/// nocturne_store_nontemporal(Pointer, Value): stores Value to *Pointer without
/// reading the cache line in.
static ExprResult checkStoreNontemporal(Sema &S, CallExpr *TheCall) {
  if (S.checkArgCount(TheCall, 2))
    return ExprError();

  ExprResult Pointer =
      S.DefaultFunctionArrayLvalueConversion(TheCall->getArg(0));
  if (Pointer.isInvalid())
    return ExprError();
  QualType PointerType = Pointer.get()->getType();
  const auto *PT = PointerType->getAs<clang::PointerType>();
  if (!PT || PT->getPointeeType().isConstQualified() ||
      !PT->getPointeeType()->isObjectType()) {
    S.Diag(Pointer.get()->getBeginLoc(), diag::err_nocturne_store_pointer)
        << PointerType << Pointer.get()->getSourceRange();
    return ExprError();
  }
  QualType ValueType = PT->getPointeeType().getUnqualifiedType();
  if (!ValueType->isDependentType() && !ValueType->isIntegerType() &&
      !ValueType->isPointerType() && !ValueType->isRealFloatingType() &&
      !ValueType->isVectorType()) {
    S.Diag(Pointer.get()->getBeginLoc(), diag::err_nocturne_store_type)
        << ValueType << Pointer.get()->getSourceRange();
    return ExprError();
  }
  if (S.RequireCompleteType(Pointer.get()->getBeginLoc(), ValueType,
                            diag::err_incomplete_type))
    return ExprError();

  // The value is converted as an assignment to the object converts it.
  InitializedEntity Entity = InitializedEntity::InitializeParameter(
      S.Context, ValueType, /*Consumed=*/false);
  ExprResult Value = S.PerformCopyInitialization(Entity, SourceLocation(),
                                                 TheCall->getArg(1));
  if (Value.isInvalid())
    return ExprError();

  TheCall->setArg(0, Pointer.get());
  TheCall->setArg(1, Value.get());
  TheCall->setType(S.Context.VoidTy);
  return TheCall;
}

std::optional<ExprResult>
SemaNocturne::CheckBuiltinFunctionCall(unsigned BuiltinID, CallExpr *TheCall) {
  using Restriction = Sema::EltwiseBuiltinArgTyRestriction;

  if (BuiltinID == Builtin::BInocturne_store_nontemporal)
    return checkStoreNontemporal(SemaRef, TheCall);

  if (BuiltinID == Builtin::BInocturne_vector_shuffle)
    return SemaRef.BuiltinShuffleVector(TheCall);

  std::optional<VectorOp> Op = getVectorOp(BuiltinID);
  if (!Op)
    return std::nullopt;

  Restriction Lanes = Restriction::None;
  switch (Op->Lanes) {
  case VectorLanes::Number:
    break;
  case VectorLanes::Integer:
    Lanes = Restriction::IntegerTy;
    break;
  case VectorLanes::Floating:
    Lanes = Restriction::FloatTy;
    break;
  case VectorLanes::SignedOrFloating:
    Lanes = Restriction::SignedIntOrFloatTy;
    break;
  }
  bool Invalid = true;
  switch (Op->Operands) {
  case 1:
    Invalid = SemaRef.PrepareBuiltinElementwiseMathOneArgCall(TheCall, Lanes);
    break;
  case 2:
    Invalid = SemaRef.BuiltinElementwiseMath(TheCall, Lanes);
    break;
  case 3:
    Invalid = SemaRef.BuiltinElementwiseTernaryMath(TheCall, Lanes);
    break;
  }
  if (Invalid)
    return ExprError();
  return TheCall;
}

ExprResult SemaNocturne::ActOnConvertExpr(SourceLocation KeywordLoc,
                                          Expr *Value, ParsedType ParsedTy,
                                          SourceLocation RParenLoc) {
  TypeSourceInfo *TInfo = nullptr;
  QualType To = SemaRef.GetTypeFromParser(ParsedTy, &TInfo);
  if (To.isNull())
    return ExprError();
  if (!TInfo)
    TInfo = getASTContext().getTrivialTypeSourceInfo(To, KeywordLoc);
  return BuildConvertExpr(KeywordLoc, Value, TInfo, RParenLoc);
}

ExprResult SemaNocturne::BuildConvertExpr(SourceLocation KeywordLoc,
                                          Expr *Value, TypeSourceInfo *TInfo,
                                          SourceLocation RParenLoc) {
  QualType To = TInfo->getType();

  // In a template the node only records the operands; it remembers its
  // keyword, so that instantiation comes back here, where a number for all
  // lanes is also taken. (Sema::ConvertVectorExpr takes a vector alone.)
  if (Value->isTypeDependent() || To->isDependentType()) {
    ConvertVectorExpr *E = ConvertVectorExpr::Create(
        getASTContext(), Value, TInfo, To, VK_PRValue, OK_Ordinary, KeywordLoc,
        RParenLoc, SemaRef.CurFPFeatureOverrides());
    E->setNocturneConvert();
    return E;
  }

  ExprResult Converted = SemaRef.DefaultFunctionArrayLvalueConversion(Value);
  if (Converted.isInvalid())
    return ExprError();
  QualType From = Converted.get()->getType();

  // A vector: every lane is converted to the lane type of the result.
  if (From->isVectorType() && To->isVectorType() &&
      From->castAs<VectorType>()->getNumElements() ==
          To->castAs<VectorType>()->getNumElements()) {
    ExprResult Result = SemaRef.ConvertVectorExpr(Converted.get(), TInfo,
                                                  KeywordLoc, RParenLoc);
    if (Result.isUsable())
      cast<ConvertVectorExpr>(Result.get())->setNocturneConvert();
    return Result;
  }

  // A number: it is converted to the lane type and written to every lane.
  if (From->isArithmeticType() && !From->isAnyComplexType() &&
      To->isVectorType()) {
    QualType Lane = To->castAs<VectorType>()->getElementType();
    CastKind Kind = SemaRef.PrepareScalarCast(Converted, Lane);
    if (Converted.isInvalid())
      return ExprError();
    Converted = SemaRef.ImpCastExprToType(Converted.get(), Lane, Kind);
    return SemaRef.ImpCastExprToType(Converted.get(), To.getUnqualifiedType(),
                                     CK_VectorSplat);
  }

  Diag(KeywordLoc, diag::err_nocturne_convert_types)
      << From << To << Value->getSourceRange();
  return ExprError();
}

//===----------------------------------------------------------------------===//
// The asm statement
//===----------------------------------------------------------------------===//

/// Whether a value of \p T can be in a place of kind \p Place.
static bool isAsmOperandType(ASTContext &Context, QualType T,
                             NocturneAsmStmt::PlaceKind Place) {
  bool General = ((T->isIntegralOrEnumerationType() && !T->isBitIntType()) ||
                  T->isPointerType() || T->isNullPtrType()) &&
                 Context.getTypeSize(T) <=
                     Context.getTypeSize(Context.getUIntPtrType());
  bool Vector = T->isRealFloatingType() || T->isVectorType();
  switch (Place) {
  case NocturneAsmStmt::General:
    return General;
  case NocturneAsmStmt::Vector:
    return Vector;
  case NocturneAsmStmt::Immediate:
    return T->isIntegralOrEnumerationType() && !T->isBitIntType();
  case NocturneAsmStmt::Register:
    return General || Vector;
  case NocturneAsmStmt::ImmediateOrGeneral:
    return General;
  case NocturneAsmStmt::Condition:
    return T->isBooleanType();
  }
  llvm_unreachable("unknown place");
}

StmtResult SemaNocturne::ActOnAsmStmt(
    SourceLocation AsmLoc, Expr *TemplateExpr,
    MutableArrayRef<ParsedAsmOperand> Parsed,
    ArrayRef<std::pair<IdentifierInfo *, SourceLocation>> ParsedClobbers,
    SourceLocation RParenLoc) {
  ASTContext &Context = getASTContext();
  const TargetInfo &Target = Context.getTargetInfo();

  auto *Template = dyn_cast_or_null<StringLiteral>(
      TemplateExpr ? TemplateExpr->IgnoreParens() : nullptr);
  if (!Template || !(Template->isOrdinary() || Template->isUTF8())) {
    Diag(TemplateExpr ? TemplateExpr->getBeginLoc() : AsmLoc,
         diag::err_nocturne_asm_template);
    return StmtError();
  }

  bool Invalid = false;
  // The registers the statement names, by the names the target knows them by.
  llvm::StringSet<> Registers;
  SmallVector<NocturneAsmStmt::Operand, 8> Operands;
  SmallVector<Expr *, 8> Values;

  for (ParsedAsmOperand &P : Parsed) {
    NocturneAsmStmt::Operand O{P.Kind, NocturneAsmStmt::General, P.Place,
                               P.KindLoc, P.PlaceLoc};
    bool OperandInvalid = false;
    StringRef Place = P.Place ? P.Place->getName() : StringRef();
    if (P.Form == ParsedAsmOperand::ImmediateOrGeneral) {
      O.Place = NocturneAsmStmt::ImmediateOrGeneral;
      if (P.Kind != NocturneAsmStmt::In) {
        Diag(P.PlaceLoc, diag::err_nocturne_asm_immediate_output) << 1;
        OperandInvalid = true;
      }
    } else if (P.Form == ParsedAsmOperand::Condition) {
      O.Place = NocturneAsmStmt::Condition;
      if (!Target.isNocturneAsmCondition(Place)) {
        Diag(P.PlaceLoc, diag::err_nocturne_asm_condition) << P.Place;
        OperandInvalid = true;
      } else if (P.Kind != NocturneAsmStmt::Out) {
        Diag(P.PlaceLoc, diag::err_nocturne_asm_condition_operand);
        OperandInvalid = true;
      }
    } else if (Place == "reg") {
      O.Place = NocturneAsmStmt::General;
    } else if (Place == "vector") {
      O.Place = NocturneAsmStmt::Vector;
      if (Target.getNocturneAsmVectorRegisterClass().empty()) {
        Diag(P.PlaceLoc, diag::err_nocturne_asm_no_vector_class);
        OperandInvalid = true;
      }
    } else if (Place == "immediate") {
      O.Place = NocturneAsmStmt::Immediate;
      if (P.Kind != NocturneAsmStmt::In) {
        Diag(P.PlaceLoc, diag::err_nocturne_asm_immediate_output) << 0;
        OperandInvalid = true;
      }
    } else if (Target.isValidGCCRegisterName(Place)) {
      O.Place = NocturneAsmStmt::Register;
      // One register under each of its names (on x86, al, ax, eax and rax).
      if (!Registers
               .insert(Target.getNormalizedGCCRegisterName(
                   Place, /*ReturnCanonical=*/true))
               .second) {
        Diag(P.PlaceLoc, diag::err_nocturne_asm_register_twice) << Place << 0;
        OperandInvalid = true;
      }
    } else {
      Diag(P.PlaceLoc, diag::err_nocturne_asm_place) << P.Place;
      OperandInvalid = true;
    }

    ExprResult Value = SemaRef.CheckPlaceholderExpr(P.Value);
    if (Value.isInvalid())
      return StmtError();
    if (P.Kind == NocturneAsmStmt::In) {
      Value = SemaRef.DefaultFunctionArrayLvalueConversion(Value.get());
      if (Value.isInvalid())
        return StmtError();
    } else if (!Value.get()->isTypeDependent() &&
               (Value.get()->isModifiableLvalue(Context) != Expr::MLV_Valid ||
                Value.get()->refersToBitField() ||
                Value.get()->refersToVectorElement() ||
                Value.get()->refersToMatrixElement())) {
      Diag(Value.get()->getBeginLoc(), diag::err_nocturne_asm_output_object)
          << P.Kind << Value.get()->getSourceRange();
      OperandInvalid = true;
    }

    QualType T = Value.get()->getType();
    if (!OperandInvalid && !T->isDependentType()) {
      if (SemaRef.RequireCompleteType(Value.get()->getBeginLoc(), T,
                                      diag::err_incomplete_type))
        return StmtError();
      if (!isAsmOperandType(Context, T.getUnqualifiedType(), O.Place) ||
          (O.Place == NocturneAsmStmt::Immediate &&
           !Value.get()->isValueDependent() &&
           !Value.get()->getIntegerConstantExpr(Context))) {
        Diag(Value.get()->getBeginLoc(), diag::err_nocturne_asm_operand_type)
            << O.Place << T
            << static_cast<unsigned>(
                   Context.getTypeSize(Context.getUIntPtrType()))
            << Value.get()->getSourceRange();
        OperandInvalid = true;
      }
    }

    // The operand's temporaries end with the operand.
    Value = SemaRef.ActOnFinishFullExpr(Value.get(), /*DiscardedValue=*/false);
    if (Value.isInvalid())
      return StmtError();

    Invalid |= OperandInvalid;
    Operands.push_back(O);
    Values.push_back(Value.get());
  }

  SmallVector<NocturneAsmStmt::Clobber, 4> Clobbers;
  for (const auto &[Register, Loc] : ParsedClobbers) {
    StringRef Name = Register->getName();
    if (!Target.isValidGCCRegisterName(Name)) {
      Diag(Loc, diag::err_nocturne_asm_unknown_register) << Name;
      Invalid = true;
      continue;
    }
    if (!Registers
             .insert(Target.getNormalizedGCCRegisterName(
                 Name, /*ReturnCanonical=*/true))
             .second) {
      Diag(Loc, diag::err_nocturne_asm_register_twice) << Name << 1;
      Invalid = true;
      continue;
    }
    Clobbers.push_back({Register, Loc});
  }

  // The template: its references, and the operands it leaves out.
  StringRef Text = Template->getString();
  auto DiagnoseTemplate = [&](size_t Offset,
                              NocturneAsmStmt::TemplateError Error) {
    SourceLocation Loc = Template->getLocationOfByte(
        Offset, SemaRef.getSourceManager(), getLangOpts(), Target);
    Diag(Loc, diag::err_nocturne_asm_template_text)
        << static_cast<unsigned>(Error);
    Invalid = true;
  };
  if (size_t Nul = Text.find('\0'); Nul != StringRef::npos) {
    DiagnoseTemplate(Nul, NocturneAsmStmt::TemplateError::Nul);
  } else {
    SmallVector<const Expr *, 8> Named(Values.begin(), Values.end());
    SmallVector<NocturneAsmStmt::TemplatePiece, 16> Pieces;
    size_t ErrorOffset = 0;
    NocturneAsmStmt::TemplateError Error = NocturneAsmStmt::parseTemplate(
        Text,
        [&](StringRef Reference) {
          return NocturneAsmStmt::findOperand(Reference, Named);
        },
        Pieces, ErrorOffset);
    if (Error != NocturneAsmStmt::TemplateError::None) {
      DiagnoseTemplate(ErrorOffset, Error);
    } else {
      llvm::SmallBitVector Used(Operands.size());
      for (const NocturneAsmStmt::TemplatePiece &Piece : Pieces)
        if (Piece.Operand >= 0)
          Used.set(Piece.Operand);
      for (unsigned I = 0; I != Operands.size(); ++I) {
        NocturneAsmStmt::PlaceKind Kind = Operands[I].Place;
        // A condition is the flags the instructions leave: it has no text.
        if (Kind == NocturneAsmStmt::Condition) {
          if (Used[I]) {
            Diag(Operands[I].KindLoc,
                 diag::err_nocturne_asm_condition_reference)
                << I;
            Invalid = true;
          }
          continue;
        }
        if (!Used[I] && Kind != NocturneAsmStmt::Register) {
          Diag(Operands[I].KindLoc, diag::err_nocturne_asm_unused_operand)
              << I;
          Invalid = true;
        }
      }
    }
  }

  if (Invalid)
    return StmtError();
  return NocturneAsmStmt::Create(Context, AsmLoc, Template, Operands, Values,
                                 Clobbers, RParenLoc);
}

bool SemaNocturne::isNakedBodyStatement(const Stmt *S) {
  const auto *Asm = dyn_cast<NocturneAsmStmt>(S);
  if (!Asm)
    return false;
  if (Asm->getNumOperands() != 0)
    Diag(Asm->operands()[0].KindLoc, diag::err_nocturne_naked_operands);
  return true;
}
