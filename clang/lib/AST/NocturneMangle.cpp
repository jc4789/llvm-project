//===--- NocturneMangle.cpp - Nocturne OS Native C++ Name Mangler ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Implements the 100% native Nocturne C++ ABI name mangling scheme specified in
// docs/nocturne-cxx-abi.md §5.
//
// All mangled identifiers use only [A-Za-z0-9_$] and begin with _N (never _Z
// or ?). There is no Itanium substitution table or ABI inheritance.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/Mangle.h"
#include "clang/AST/APValue.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclObjC.h"
#include "clang/AST/DeclOpenMP.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/ExprObjC.h"
#include "clang/AST/NestedNameSpecifier.h"
#include "clang/AST/TemplateBase.h"
#include "clang/AST/TemplateName.h"
#include "clang/AST/Type.h"
#include "clang/Basic/ABI.h"
#include "clang/Basic/Module.h"
#include "clang/Basic/OperatorKinds.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/Basic/Thunk.h"
#include "llvm/ADT/APFloat.h"
#include "llvm/ADT/APInt.h"
#include "llvm/ADT/APSInt.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/raw_ostream.h"
#include <algorithm>

using namespace clang;

namespace {

static const DeclContext *getEffectiveDeclContext(const Decl *D) {
  if (const auto *VD = dyn_cast<VarDecl>(D))
    if (VD->isExternC())
      return D->getASTContext().getTranslationUnitDecl();

  if (const auto *FD = dyn_cast<FunctionDecl>(D))
    if (FD->isExternC())
      return D->getASTContext().getTranslationUnitDecl();

  const DeclContext *DC = D->getDeclContext();
  if (isa<CapturedDecl>(DC) || isa<OMPDeclareReductionDecl>(DC) ||
      isa<OMPDeclareMapperDecl>(DC))
    DC = DC->getParent();

  return DC->getRedeclContext();
}

static const DeclContext *getEffectiveParentContext(const DeclContext *DC) {
  const DeclContext *Parent = DC->getParent();
  if (!Parent)
    return nullptr;
  return Parent->getRedeclContext();
}

static bool isLambdaRecord(const NamedDecl *ND) {
  const auto *RD = dyn_cast<CXXRecordDecl>(ND);
  return RD && RD->isLambda();
}

static int64_t getVCallOffsetOffset(const ThisAdjustment &Adj) {
  return Adj.Virtual.Itanium.VCallOffsetOffset;
}

static int64_t getVBaseOffsetOffset(const ReturnAdjustment &Adj) {
  return Adj.Virtual.Itanium.VBaseOffsetOffset;
}

static bool isIdentifierSafeChar(char C) {
  return (C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z') ||
         (C >= '0' && C <= '9') || C == '_' || C == '$';
}

class NocturneMangleContextImpl final : public NocturneMangleContext {
  using DiscriminatorKeyTy =
      std::pair<const DeclContext *, const IdentifierInfo *>;
  llvm::DenseMap<DiscriminatorKeyTy, unsigned> LocalDiscriminator;
  llvm::DenseMap<const NamedDecl *, unsigned> Uniquifier;
  bool NeedsUniqueInternalLinkageNames = false;

public:
  explicit NocturneMangleContextImpl(ASTContext &Context,
                                     DiagnosticsEngine &Diags,
                                     bool IsAux = false)
      : NocturneMangleContext(Context, Diags, IsAux) {}

  bool getNextDiscriminator(const NamedDecl *ND, unsigned &Disc) {
    if (isLambdaRecord(ND))
      return false;

    if (const auto *TD = dyn_cast<TagDecl>(ND))
      if (TD->getName().empty() && !TD->getTypedefNameForAnonDecl())
        return false;

    if (ND->isExternallyVisible()) {
      unsigned N = getASTContext().getManglingNumber(ND, isAux());
      if (N <= 1)
        return false;
      Disc = N - 1;
      return true;
    }

    unsigned &N = Uniquifier[ND];
    if (!N) {
      const DeclContext *DC = getEffectiveDeclContext(ND);
      N = ++LocalDiscriminator[{DC, ND->getIdentifier()}];
    }
    if (N <= 1)
      return false;
    Disc = N - 1;
    return true;
  }

  bool isUniqueInternalLinkageDecl(const NamedDecl *ND) override {
    if (!NeedsUniqueInternalLinkageNames)
      return false;
    if (!ND || !ND->getDeclContext()->getRedeclContext()->isFileContext())
      return false;
    if (const auto *FD = dyn_cast<FunctionDecl>(ND))
      return FD->getFormalLinkage() == Linkage::Internal;
    if (const auto *VD = dyn_cast<VarDecl>(ND))
      return VD->getFormalLinkage() == Linkage::Internal;
    return false;
  }

  void needsUniqueInternalLinkageNames() override {
    NeedsUniqueInternalLinkageNames = true;
  }

  std::string getLambdaString(const CXXRecordDecl *Lambda) override {
    assert(Lambda->isLambda() && "RD must be a lambda!");
    std::string Name("<lambda_");
    unsigned Num = Lambda->getLambdaManglingNumber();
    if (!Num)
      Num = getAnonymousStructId(Lambda);
    Name += llvm::utostr(Num);
    Name += '>';
    return Name;
  }

  bool shouldMangleCXXName(const NamedDecl *D) override;
  bool shouldMangleStringLiteral(const StringLiteral *) override {
    return false;
  }

  void mangleCXXName(GlobalDecl GD, raw_ostream &Out) override;
  void mangleThunk(const CXXMethodDecl *MD, const ThunkInfo &Thunk,
                   bool ElideOverrideInfo, raw_ostream &Out) override;
  void mangleCXXDtorThunk(const CXXDestructorDecl *DD, CXXDtorType Type,
                          const ThunkInfo &Thunk, bool ElideOverrideInfo,
                          raw_ostream &Out) override;
  void mangleReferenceTemporary(const VarDecl *D, unsigned ManglingNumber,
                                raw_ostream &Out) override;
  void mangleCXXVTable(const CXXRecordDecl *RD, raw_ostream &Out) override;
  void mangleCXXCtorVTable(const CXXRecordDecl *RD, int64_t Offset,
                           const CXXRecordDecl *Type,
                           raw_ostream &Out) override;
  void mangleCXXVTT(const CXXRecordDecl *RD, raw_ostream &Out) override;
  void mangleCXXRTTI(QualType T, raw_ostream &Out) override;
  void mangleCXXRTTIBaseArray(const CXXRecordDecl *RD,
                              raw_ostream &Out) override;
  void mangleCXXRTTIName(QualType T, raw_ostream &Out,
                         bool NormalizeIntegers = false) override;
  void mangleCanonicalTypeName(QualType T, raw_ostream &Out,
                               bool NormalizeIntegers = false) override;
  void mangleStringLiteral(const StringLiteral *SL, raw_ostream &Out) override;
  void mangleStaticGuardVariable(const VarDecl *D, raw_ostream &Out) override;
  void mangleDynamicInitializer(const VarDecl *D, raw_ostream &Out) override;
  void mangleDynamicAtExitDestructor(const VarDecl *D,
                                     raw_ostream &Out) override;
  void mangleSEHFilterExpression(GlobalDecl EnclosingDecl,
                                 raw_ostream &Out) override;
  void mangleSEHFinallyBlock(GlobalDecl EnclosingDecl,
                             raw_ostream &Out) override;
  void mangleThreadLocalInit(const VarDecl *D, raw_ostream &Out) override;
  void mangleThreadLocalWrapper(const VarDecl *D, raw_ostream &Out) override;
  void mangleLambdaSig(const CXXRecordDecl *Lambda, raw_ostream &Out) override;
  void mangleModuleInitializer(const Module *M, raw_ostream &Out) override;
};

/// Core recursive Nocturne name mangler.
class NocturneNameMangler {
  NocturneMangleContextImpl &Context;
  raw_ostream &Out;
  bool NormalizeIntegers = false;

  ASTContext &getASTContext() const { return Context.getASTContext(); }

public:
  NocturneNameMangler(NocturneMangleContextImpl &C, raw_ostream &Out,
                      bool NormalizeIntegers = false)
      : Context(C), Out(Out), NormalizeIntegers(NormalizeIntegers) {}

  raw_ostream &getStream() { return Out; }

  //===--------------------------------------------------------------------===//
  // Low-level identifier and integer helpers
  //===--------------------------------------------------------------------===//

  void mangleSourceName(StringRef Name) {
    bool AllSafe = true;
    for (char C : Name) {
      if (!isIdentifierSafeChar(C)) {
        AllSafe = false;
        break;
      }
    }
    if (AllSafe) {
      Out << Name.size() << Name;
      return;
    }

    SmallString<64> Escaped;
    for (unsigned char C : Name) {
      if (isIdentifierSafeChar(static_cast<char>(C)) && C != '$') {
        Escaped.push_back(static_cast<char>(C));
      } else {
        Escaped.push_back('$');
        Escaped.push_back(llvm::hexdigit((C >> 4) & 0xF, /*LowerCase=*/false));
        Escaped.push_back(llvm::hexdigit(C & 0xF, /*LowerCase=*/false));
      }
    }
    Out << Escaped.size() << Escaped;
  }

  void mangleSourceName(const IdentifierInfo *II) {
    assert(II && "Expected non-null IdentifierInfo");
    mangleSourceName(II->getName());
  }

  void mangleSignedInt(int64_t V) {
    if (V < 0) {
      Out << 'n';
      // Avoid UB on INT64_MIN.
      uint64_t Mag = ~static_cast<uint64_t>(V) + 1ULL;
      Out << Mag;
    } else {
      Out << static_cast<uint64_t>(V);
    }
  }

  void mangleAPSInt(const llvm::APSInt &Val) {
    SmallString<32> Buf;
    if (Val.isSigned() && Val.isNegative()) {
      Out << 'n';
      llvm::APInt Mag = -Val;
      Mag.toString(Buf, /*Radix=*/10, /*Signed=*/false);
    } else {
      Val.toString(Buf, /*Radix=*/10, /*Signed=*/false);
    }
    Out << Buf;
  }

  void mangleAPIntUnsigned(const llvm::APInt &Val) {
    SmallString<32> Buf;
    Val.toString(Buf, /*Radix=*/10, /*Signed=*/false);
    Out << Buf;
  }

  void mangleAPFloatHex(const llvm::APFloat &Val) {
    SmallString<32> Buf;
    Val.bitcastToAPInt().toString(Buf, /*Radix=*/16, /*Signed=*/false);
    Out << Buf;
  }

  void mangleModuleName(const Module *M) {
    if (!M)
      return;
    std::string Full = M->getFullModuleName();
    StringRef S(Full);
    while (!S.empty()) {
      size_t Dot = S.find('.');
      size_t Colon = S.find(':');
      size_t Pos = std::min(Dot, Colon);
      StringRef Part = (Pos == StringRef::npos) ? S : S.substr(0, Pos);
      if (!Part.empty())
        mangleSourceName(Part);
      if (Pos == StringRef::npos)
        break;
      if (S[Pos] == ':')
        Out << 'P';
      S = S.substr(Pos + 1);
    }
  }

  //===--------------------------------------------------------------------===//
  // Scope and entity mangling (docs/nocturne-cxx-abi.md §5.1, §5.2)
  //===--------------------------------------------------------------------===//

  void collectScopeChain(const DeclContext *DC,
                         SmallVectorImpl<const DeclContext *> &Chain) {
    while (DC && !DC->isTranslationUnit()) {
      DC = DC->getRedeclContext();
      if (DC->isTranslationUnit())
        break;
      if (isa<LinkageSpecDecl>(DC) || isa<ExternCContextDecl>(DC) ||
          isa<ExportDecl>(DC)) {
        DC = getEffectiveParentContext(DC);
        continue;
      }
      Chain.push_back(DC);
      // If this is a lambda whose context decl is a variable/field/param in an
      // enclosing namespace/class, keep walking up via DC's parent.
      DC = getEffectiveParentContext(DC);
    }
    std::reverse(Chain.begin(), Chain.end());
  }

  void mangleScopeElement(const DeclContext *DC) {
    if (const auto *NS = dyn_cast<NamespaceDecl>(DC)) {
      if (NS->isAnonymousNamespace()) {
        Out << 'A';
      } else {
        mangleSourceName(NS->getIdentifier());
      }
      return;
    }

    if (const auto *RD = dyn_cast<CXXRecordDecl>(DC)) {
      mangleTagEntity(RD);
      return;
    }

    if (const auto *RD = dyn_cast<RecordDecl>(DC)) {
      mangleTagEntity(RD);
      return;
    }

    if (const auto *ED = dyn_cast<EnumDecl>(DC)) {
      mangleTagEntity(ED);
      return;
    }

    if (const auto *FD = dyn_cast<FunctionDecl>(DC)) {
      // Local function scope: L <fn-mangling> E
      Out << 'L';
      GlobalDecl EnclosingGD;
      if (const auto *CD = dyn_cast<CXXConstructorDecl>(FD))
        EnclosingGD = GlobalDecl(CD, Ctor_Complete);
      else if (const auto *DD = dyn_cast<CXXDestructorDecl>(FD))
        EnclosingGD = GlobalDecl(DD, Dtor_Complete);
      else
        EnclosingGD = GlobalDecl(FD);
      mangleEncoding(EnclosingGD);
      Out << 'E';
      return;
    }

    if (const auto *BD = dyn_cast<BlockDecl>(DC)) {
      Out << "UB" << Context.getBlockId(BD, /*Local=*/true) << '_';
      return;
    }

    if (const auto *ND = dyn_cast<NamedDecl>(DC)) {
      if (const IdentifierInfo *II = ND->getIdentifier())
        mangleSourceName(II);
    }
  }

  void mangleScope(const DeclContext *DC, const Module *OwningMod = nullptr,
                   const Decl *LambdaCtxDecl = nullptr) {
    SmallVector<const DeclContext *, 8> Chain;
    collectScopeChain(DC, Chain);

    bool HasModule = OwningMod && !OwningMod->isGlobalModule();
    bool HasLambdaCtx =
        LambdaCtxDecl && (isa<VarDecl>(LambdaCtxDecl) ||
                          isa<FieldDecl>(LambdaCtxDecl) ||
                          isa<ParmVarDecl>(LambdaCtxDecl));

    if (Chain.empty() && !HasModule && !HasLambdaCtx)
      return;

    Out << 'S';
    if (HasModule) {
      Out << 'M';
      mangleModuleName(OwningMod);
      Out << '_';
    }
    for (const DeclContext *Elem : Chain)
      mangleScopeElement(Elem);
    if (HasLambdaCtx) {
      if (const auto *ND = dyn_cast<NamedDecl>(LambdaCtxDecl)) {
        Out << 'D';
        if (const IdentifierInfo *II = ND->getIdentifier())
          mangleSourceName(II);
        else
          Out << "0_";
      }
    }
    Out << 'E';
  }

  void mangleLambdaEntity(const CXXRecordDecl *Lambda) {
    assert(Lambda->isLambda());
    // UL <index> _ <sig> E (docs/nocturne-cxx-abi.md §5.2)
    Out << "UL";
    unsigned Num = Lambda->getLambdaManglingNumber();
    if (!Num)
      Num = Context.getAnonymousStructId(Lambda);
    Out << Num << '_';
    mangleLambdaSignature(Lambda);
    Out << 'E';
  }

  void mangleLambdaSignature(const CXXRecordDecl *Lambda) {
    const CXXMethodDecl *CallOp = Lambda->getLambdaCallOperator();
    if (!CallOp) {
      Out << 'v';
      return;
    }

    // Encode generic lambda template parameters if present.
    if (const FunctionTemplateDecl *FTD =
            CallOp->getDescribedFunctionTemplate()) {
      if (const TemplateParameterList *TPL = FTD->getTemplateParameters()) {
        Out << 'T';
        for (const NamedDecl *Param : *TPL) {
          if (const auto *TTP = dyn_cast<TemplateTypeParmDecl>(Param)) {
            Out << (TTP->isParameterPack() ? "Tp" : "T");
          } else if (const auto *NTTP =
                         dyn_cast<NonTypeTemplateParmDecl>(Param)) {
            Out << (NTTP->isParameterPack() ? "Np" : "N");
            mangleType(NTTP->getType());
          } else if (const auto *TTTP =
                         dyn_cast<TemplateTemplateParmDecl>(Param)) {
            Out << (TTTP->isParameterPack() ? "Xp" : "X");
          }
        }
        Out << 'E';
      }
    }

    if (CallOp->param_empty() && !CallOp->isVariadic()) {
      Out << 'v';
      return;
    }

    for (const ParmVarDecl *PVD : CallOp->parameters())
      mangleType(PVD->getType());
    if (CallOp->isVariadic())
      Out << 'Z';
  }

  void mangleTagEntity(const TagDecl *TD) {
    if (const auto *CXXRD = dyn_cast<CXXRecordDecl>(TD)) {
      if (CXXRD->isLambda()) {
        mangleLambdaEntity(CXXRD);
        return;
      }
    }

    if (const IdentifierInfo *II = TD->getIdentifier()) {
      mangleSourceName(II);
    } else if (const TypedefNameDecl *TND = TD->getTypedefNameForAnonDecl()) {
      mangleSourceName(TND->getIdentifier());
    } else if (const auto *RD = dyn_cast<RecordDecl>(TD)) {
      if (const FieldDecl *FirstField = RD->findFirstNamedDataMember()) {
        Out << "UA";
        mangleSourceName(FirstField->getIdentifier());
      } else {
        Out << 'U' << Context.getAnonymousStructId(TD) << '_';
      }
    } else {
      Out << 'U' << Context.getAnonymousStructId(TD) << '_';
    }

    if (const auto *CTSD = dyn_cast<ClassTemplateSpecializationDecl>(TD))
      mangleTemplateArgs(CTSD->getTemplateArgs().asArray());

    unsigned Disc = 0;
    if (getEffectiveDeclContext(TD)->isFunctionOrMethod() &&
        Context.getNextDiscriminator(TD, Disc)) {
      Out << '_' << Disc;
    }
  }

  /// Mangles `<type-path>` for a record/enum: `<scope>` `<tag-entity>`.
  void mangleTypePath(const TagDecl *TD) {
    const Decl *LambdaCtx = nullptr;
    if (const auto *CXXRD = dyn_cast<CXXRecordDecl>(TD))
      if (CXXRD->isLambda())
        LambdaCtx = CXXRD->getLambdaContextDecl();
    mangleScope(getEffectiveDeclContext(TD), TD->getOwningModuleForLinkage(),
                LambdaCtx);
    mangleTagEntity(TD);
  }

  /// Mangles overloaded operator code per docs/nocturne-cxx-abi.md §5.2.
  void mangleOperatorName(OverloadedOperatorKind Op) {
    switch (Op) {
    case OO_New:                Out << "Onw"; return;
    case OO_Array_New:          Out << "Ona"; return;
    case OO_Delete:             Out << "Odl"; return;
    case OO_Array_Delete:       Out << "Oda"; return;
    case OO_Plus:               Out << "Opl"; return;
    case OO_Minus:              Out << "Omi"; return;
    case OO_Star:               Out << "Oml"; return;
    case OO_Slash:              Out << "Odv"; return;
    case OO_Percent:            Out << "Orm"; return;
    case OO_Amp:                Out << "Oan"; return;
    case OO_Pipe:               Out << "Oor"; return;
    case OO_Caret:              Out << "Oeo"; return;
    case OO_Tilde:              Out << "Oco"; return;
    case OO_Exclaim:            Out << "Ont"; return;
    case OO_Equal:              Out << "Oas"; return;
    case OO_Less:               Out << "Olt"; return;
    case OO_Greater:            Out << "Ogt"; return;
    case OO_EqualEqual:         Out << "Oeq"; return;
    case OO_ExclaimEqual:       Out << "One"; return;
    case OO_LessEqual:          Out << "Ole"; return;
    case OO_GreaterEqual:       Out << "Oge"; return;
    case OO_Spaceship:          Out << "Oss"; return;
    case OO_LessLess:           Out << "Ols"; return;
    case OO_GreaterGreater:     Out << "Ors"; return;
    case OO_AmpAmp:             Out << "Oaa"; return;
    case OO_PipePipe:           Out << "Ooo"; return;
    case OO_PlusPlus:           Out << "Opp"; return;
    case OO_MinusMinus:         Out << "Omm"; return;
    case OO_Comma:              Out << "Ocm"; return;
    case OO_ArrowStar:          Out << "Opm"; return;
    case OO_Arrow:              Out << "Opt"; return;
    case OO_Call:               Out << "Ocl"; return;
    case OO_Subscript:          Out << "Oix"; return;
    case OO_Coawait:            Out << "Oaw"; return;
    case OO_PlusEqual:          Out << "Ope"; return;
    case OO_MinusEqual:         Out << "Ome"; return;
    case OO_StarEqual:          Out << "Ose"; return;
    case OO_SlashEqual:         Out << "Ode"; return;
    case OO_PercentEqual:       Out << "Ore"; return;
    case OO_CaretEqual:         Out << "Oxe"; return;
    case OO_AmpEqual:           Out << "Oae"; return;
    case OO_PipeEqual:          Out << "Ooe"; return;
    case OO_LessLessEqual:      Out << "OlA"; return;
    case OO_GreaterGreaterEqual: Out << "OrA"; return;
    case OO_Conditional:        Out << "Oqu"; return;
    case OO_None:
    case NUM_OVERLOADED_OPERATORS:
      llvm_unreachable("Invalid overloaded operator kind");
    }
    llvm_unreachable("Unhandled OverloadedOperatorKind");
  }

  void mangleUnqualifiedName(const NamedDecl *ND, GlobalDecl GD = {}) {
    if (const auto *CD = dyn_cast<CXXConstructorDecl>(ND)) {
      CXXCtorType CT =
          (GD.getDecl() == ND) ? GD.getCtorType() : Ctor_Complete;
      switch (CT) {
      case Ctor_Complete: Out << "K1"; return;
      case Ctor_Base:     Out << "K2"; return;
      default:            Out << "K3"; return;
      }
    }

    if (const auto *DD = dyn_cast<CXXDestructorDecl>(ND)) {
      CXXDtorType DT =
          (GD.getDecl() == ND) ? GD.getDtorType() : Dtor_Complete;
      switch (DT) {
      case Dtor_Deleting: Out << "D0"; return;
      case Dtor_Complete: Out << "D1"; return;
      case Dtor_Base:     Out << "D2"; return;
      default:            Out << "D3"; return;
      }
    }

    if (const auto *DD = dyn_cast<DecompositionDecl>(ND)) {
      Out << "UD";
      for (const BindingDecl *BD : DD->bindings())
        mangleSourceName(BD->getIdentifier());
      Out << 'E';
      return;
    }

    DeclarationName Name = ND->getDeclName();
    switch (Name.getNameKind()) {
    case DeclarationName::Identifier:
      if (const IdentifierInfo *II = Name.getAsIdentifierInfo()) {
        mangleSourceName(II);
      } else if (const auto *VD = dyn_cast<VarDecl>(ND)) {
        // Anonymous union variable: use first named member if any.
        if (const auto *RD = VD->getType()->getAsRecordDecl()) {
          if (const FieldDecl *First = RD->findFirstNamedDataMember()) {
            Out << "UA";
            mangleSourceName(First->getIdentifier());
            return;
          }
        }
        Out << 'U' << Context.getAnonymousStructId(ND) << '_';
      } else {
        Out << 'U' << Context.getAnonymousStructId(ND) << '_';
      }
      return;

    case DeclarationName::CXXOperatorName:
      mangleOperatorName(Name.getCXXOverloadedOperator());
      return;

    case DeclarationName::CXXConversionFunctionName: {
      Out << "OC";
      QualType ConvTy = Name.getCXXNameType();
      if (const auto *ConvD = dyn_cast<CXXConversionDecl>(ND))
        ConvTy = ConvD->getConversionType();
      mangleType(ConvTy);
      return;
    }

    case DeclarationName::CXXLiteralOperatorName:
      Out << "OL";
      mangleSourceName(Name.getCXXLiteralIdentifier());
      return;

    case DeclarationName::CXXDeductionGuideName:
      Out << "OG";
      if (const TemplateDecl *TD = Name.getCXXDeductionGuideTemplate())
        mangleSourceName(TD->getIdentifier());
      return;

    case DeclarationName::CXXConstructorName:
      Out << "K1";
      return;

    case DeclarationName::CXXDestructorName:
      Out << "D1";
      return;

    case DeclarationName::ObjCZeroArgSelector:
    case DeclarationName::ObjCOneArgSelector:
    case DeclarationName::ObjCMultiArgSelector:
      mangleSourceName(Name.getAsString());
      return;

    case DeclarationName::CXXUsingDirective:
      Out << "U0_";
      return;
    }
    llvm_unreachable("Unhandled DeclarationName::NameKind");
  }

  /// Mangles `<scope>` `<entity>` [ `<template-args>` ] (no `_N` prefix, no
  /// function signature). Used for variables, guards, dynamic init/dtor, TLS,
  /// and ref temps.
  void mangleDeclPath(const NamedDecl *ND, GlobalDecl GD = {}) {
    mangleScope(getEffectiveDeclContext(ND), ND->getOwningModuleForLinkage());
    mangleUnqualifiedName(ND, GD);

    if (const auto *VTSD = dyn_cast<VarTemplateSpecializationDecl>(ND))
      mangleTemplateArgs(VTSD->getTemplateArgs().asArray());
    else if (const auto *CTSD = dyn_cast<ClassTemplateSpecializationDecl>(ND))
      mangleTemplateArgs(CTSD->getTemplateArgs().asArray());
    else if (const auto *FD = dyn_cast<FunctionDecl>(ND)) {
      if (const TemplateArgumentList *TAL = FD->getTemplateSpecializationArgs())
        mangleTemplateArgs(TAL->asArray());
    }

    // Disambiguate multiple local static variables / local tags with the same
    // name in different blocks of the same function.
    unsigned Disc = 0;
    if (getEffectiveDeclContext(ND)->isFunctionOrMethod() &&
        Context.getNextDiscriminator(ND, Disc)) {
      Out << '_' << Disc;
    }
  }

  /// Mangles `<fn-sig>`: `F` [ `q<cv-ref-noexcept-explicit-this>_` ]
  /// `<param-types>...` [ `Z` ] `E`.
  void mangleFunctionSignature(const FunctionProtoType *FPT,
                               bool IsExplicitObjectMethod = false) {
    Out << 'F';
    Qualifiers MethodQuals = FPT->getMethodQuals();
    RefQualifierKind RQ = FPT->getRefQualifier();
    bool IsNoexcept = FPT->isNothrow(/*ResultIfDependent=*/false);

    if (MethodQuals.hasConst() || MethodQuals.hasVolatile() ||
        MethodQuals.hasRestrict() || RQ != RQ_None || IsNoexcept ||
        IsExplicitObjectMethod) {
      Out << 'q';
      if (MethodQuals.hasConst())
        Out << 'c';
      if (MethodQuals.hasVolatile())
        Out << 'v';
      if (MethodQuals.hasRestrict())
        Out << 'r';
      if (RQ == RQ_LValue)
        Out << 'L';
      else if (RQ == RQ_RValue)
        Out << 'R';
      if (IsNoexcept)
        Out << 'N';
      if (IsExplicitObjectMethod)
        Out << 'H';
      Out << '_';
    }

    for (QualType ParamTy : FPT->param_types())
      mangleType(ParamTy);

    if (FPT->isVariadic())
      Out << 'Z';
    Out << 'E';
  }

  /// Mangles full entity encoding (without leading `_N`):
  /// `<scope>` `<entity>` [ `<template-args>` ] [ `R<ret>` ] [ `<fn-sig>` ]
  void mangleEncoding(GlobalDecl GD) {
    const auto *ND = cast<NamedDecl>(GD.getDecl());
    mangleDeclPath(ND, GD);

    if (const auto *FD = dyn_cast<FunctionDecl>(ND)) {
      const auto *FT = FD->getType()->getAs<FunctionType>();
      // Include return type for function template specializations (other than
      // ctors, dtors, and conversion operators whose target type is already
      // in OC<type>) so SFINAE/return-type-differentiated templates never
      // collide.
      bool IsTemplateSpec = FD->getTemplateSpecializationArgs() != nullptr;
      bool IsSpecialReturn = isa<CXXConstructorDecl>(FD) ||
                             isa<CXXDestructorDecl>(FD) ||
                             isa<CXXConversionDecl>(FD);
      if (IsTemplateSpec && !IsSpecialReturn && FT) {
        Out << 'R';
        mangleType(FT->getReturnType());
      }

      bool IsExplicitObj = false;
      if (const auto *MD = dyn_cast<CXXMethodDecl>(FD))
        IsExplicitObj = MD->isExplicitObjectMemberFunction();

      if (const auto *FPT = dyn_cast_or_null<FunctionProtoType>(FT)) {
        mangleFunctionSignature(FPT, IsExplicitObj);
      } else if (FT) {
        Out << "FE";
      }
    }
  }

  //===--------------------------------------------------------------------===//
  // Template names & template arguments (docs/nocturne-cxx-abi.md §5.2)
  //===--------------------------------------------------------------------===//

  void mangleNestedNameSpecifier(NestedNameSpecifier NNS) {
    if (!NNS)
      return;
    switch (NNS.getKind()) {
    case NestedNameSpecifier::Kind::Null:
    case NestedNameSpecifier::Kind::Global:
      return;
    case NestedNameSpecifier::Kind::Namespace: {
      auto [NS, Prefix] = NNS.getAsNamespaceAndPrefix();
      mangleNestedNameSpecifier(Prefix);
      const NamespaceDecl *CanonNS = NS->getNamespace();
      if (CanonNS->isAnonymousNamespace())
        Out << 'A';
      else
        mangleSourceName(CanonNS->getIdentifier());
      return;
    }
    case NestedNameSpecifier::Kind::Type:
      mangleType(QualType(NNS.getAsType(), 0));
      return;
    case NestedNameSpecifier::Kind::MicrosoftSuper:
      if (const CXXRecordDecl *RD = NNS.getAsMicrosoftSuper())
        mangleTypePath(RD);
      return;
    }
  }

  void mangleTemplateName(TemplateName TN) {
    if (TN.isNull()) {
      Out << "0_";
      return;
    }

    switch (TN.getKind()) {
    case TemplateName::Template:
    case TemplateName::UsingTemplate:
    case TemplateName::DeducedTemplate: {
      const TemplateDecl *TD = TN.getAsTemplateDecl();
      if (!TD) {
        Out << "0_";
        return;
      }
      if (const auto *TTPD = dyn_cast<TemplateTemplateParmDecl>(TD)) {
        Out << 'J' << TTPD->getDepth() << '_' << TTPD->getIndex() << '_';
        return;
      }
      mangleScope(getEffectiveDeclContext(TD), TD->getOwningModuleForLinkage());
      mangleUnqualifiedName(TD);
      return;
    }
    case TemplateName::QualifiedTemplate:
      mangleTemplateName(
          TN.getAsQualifiedTemplateName()->getUnderlyingTemplate());
      return;
    case TemplateName::SubstTemplateTemplateParm:
      mangleTemplateName(
          TN.getAsSubstTemplateTemplateParm()->getReplacement());
      return;
    case TemplateName::SubstTemplateTemplateParmPack: {
      const auto *Pack = TN.getAsSubstTemplateTemplateParmPack();
      Out << "JP" << Pack->getIndex() << '_';
      return;
    }
    case TemplateName::DependentTemplate: {
      const DependentTemplateName *DTN = TN.getAsDependentTemplateName();
      Out << 'S';
      mangleNestedNameSpecifier(DTN->getQualifier());
      Out << 'E';
      IdentifierOrOverloadedOperator Name = DTN->getName();
      if (const IdentifierInfo *II = Name.getIdentifier())
        mangleSourceName(II);
      else
        mangleOperatorName(Name.getOperator());
      return;
    }
    case TemplateName::OverloadedTemplate: {
      const OverloadedTemplateStorage *OTS = TN.getAsOverloadedTemplate();
      if (OTS->size() > 0)
        mangleUnqualifiedName(*OTS->begin());
      else
        Out << "0_";
      return;
    }
    case TemplateName::AssumedTemplate:
      Out << "0_";
      return;
    }
  }

  void mangleAPValue(const APValue &Val, QualType Ty) {
    switch (Val.getKind()) {
    case APValue::None:
    case APValue::Indeterminate:
      Out << 'u';
      return;
    case APValue::Int:
      Out << 'i';
      mangleAPSInt(Val.getInt());
      Out << '_';
      return;
    case APValue::Float:
      Out << 'f';
      mangleAPFloatHex(Val.getFloat());
      Out << '_';
      return;
    case APValue::FixedPoint:
      Out << 'x';
      mangleAPSInt(Val.getFixedPoint().getValue());
      Out << '_';
      return;
    case APValue::ComplexInt:
      Out << "ci";
      mangleAPSInt(Val.getComplexIntReal());
      Out << '_';
      mangleAPSInt(Val.getComplexIntImag());
      Out << '_';
      return;
    case APValue::ComplexFloat:
      Out << "cf";
      mangleAPFloatHex(Val.getComplexFloatReal());
      Out << '_';
      mangleAPFloatHex(Val.getComplexFloatImag());
      Out << '_';
      return;
    case APValue::LValue: {
      Out << 'l';
      if (Val.isNullPointer()) {
        Out << "0_";
        return;
      }
      APValue::LValueBase Base = Val.getLValueBase();
      if (const auto *VD = Base.dyn_cast<const ValueDecl *>()) {
        mangleDeclPath(VD);
      } else if (const auto *E = Base.dyn_cast<const Expr *>()) {
        mangleExpr(E);
      } else {
        Out << '0';
      }
      Out << '_';
      mangleSignedInt(Val.getLValueOffset().getQuantity());
      Out << '_';
      return;
    }
    case APValue::Vector: {
      unsigned N = Val.getVectorLength();
      QualType ElemTy =
          Ty->isVectorType() ? Ty->castAs<VectorType>()->getElementType() : Ty;
      Out << 'v' << N << '_';
      for (unsigned I = 0; I < N; ++I)
        mangleAPValue(Val.getVectorElt(I), ElemTy);
      Out << 'E';
      return;
    }
    case APValue::Matrix: {
      unsigned Rows = Val.getMatrixNumRows();
      unsigned Cols = Val.getMatrixNumColumns();
      unsigned Total = Val.getMatrixNumElements();
      QualType ElemTy = Ty->isMatrixType()
                            ? Ty->castAs<MatrixType>()->getElementType()
                            : Ty;
      Out << 'M' << Rows << '_' << Cols << '_';
      for (unsigned I = 0; I < Total; ++I)
        mangleAPValue(Val.getMatrixElt(I), ElemTy);
      Out << 'E';
      return;
    }
    case APValue::Array: {
      unsigned Size = Val.getArraySize();
      unsigned Init = Val.getArrayInitializedElts();
      QualType ElemTy =
          Ty->isArrayType() ? Ty->castAsArrayTypeUnsafe()->getElementType()
                            : Ty;
      Out << 'a' << Size << '_';
      for (unsigned I = 0; I < Init; ++I)
        mangleAPValue(Val.getArrayInitializedElt(I), ElemTy);
      if (Val.hasArrayFiller()) {
        Out << 'F';
        mangleAPValue(Val.getArrayFiller(), ElemTy);
      }
      Out << 'E';
      return;
    }
    case APValue::Struct: {
      Out << 's';
      const CXXRecordDecl *RD = Ty->getAsCXXRecordDecl();
      unsigned NumBases = Val.getStructNumBases();
      if (RD) {
        unsigned BIdx = 0;
        for (const CXXBaseSpecifier &BS : RD->bases()) {
          if (BIdx < NumBases)
            mangleAPValue(Val.getStructBase(BIdx), BS.getType());
          ++BIdx;
        }
      } else {
        for (unsigned I = 0; I < NumBases; ++I)
          mangleAPValue(Val.getStructBase(I), QualType());
      }
      const RecordDecl *RecD = Ty->getAsRecordDecl();
      unsigned NumFields = Val.getStructNumFields();
      if (RecD) {
        unsigned FIdx = 0;
        for (const FieldDecl *FD : RecD->fields()) {
          if (FIdx < NumFields)
            mangleAPValue(Val.getStructField(FIdx), FD->getType());
          ++FIdx;
        }
      } else {
        for (unsigned I = 0; I < NumFields; ++I)
          mangleAPValue(Val.getStructField(I), QualType());
      }
      Out << 'E';
      return;
    }
    case APValue::Union: {
      Out << 'U';
      if (const FieldDecl *FD = Val.getUnionField()) {
        if (const IdentifierInfo *II = FD->getIdentifier())
          mangleSourceName(II);
        else
          Out << FD->getFieldIndex() << '_';
        mangleAPValue(Val.getUnionValue(), FD->getType());
      } else {
        Out << "0_";
      }
      Out << 'E';
      return;
    }
    case APValue::MemberPointer: {
      Out << 'm';
      if (const ValueDecl *D = Val.getMemberPointerDecl())
        mangleDeclPath(D);
      else
        Out << '0';
      Out << '_';
      return;
    }
    case APValue::AddrLabelDiff:
      Out << 'd';
      return;
    }
  }

  void mangleTemplateArg(const TemplateArgument &Arg) {
    switch (Arg.getKind()) {
    case TemplateArgument::Null:
      Out << "N0";
      return;
    case TemplateArgument::Type:
      mangleType(Arg.getAsType());
      return;
    case TemplateArgument::Integral:
      Out << 'I';
      mangleType(Arg.getIntegralType());
      mangleAPSInt(Arg.getAsIntegral());
      Out << '_';
      return;
    case TemplateArgument::NullPtr:
      Out << 'N';
      mangleType(Arg.getNullPtrType());
      return;
    case TemplateArgument::Declaration: {
      Out << 'W';
      const ValueDecl *D = Arg.getAsDecl();
      if (const auto *FD = dyn_cast<FunctionDecl>(D)) {
        mangleEncoding(GlobalDecl(FD));
      } else {
        mangleDeclPath(D);
      }
      Out << 'E';
      return;
    }
    case TemplateArgument::StructuralValue:
      Out << 'H';
      mangleType(Arg.getStructuralValueType());
      mangleAPValue(Arg.getAsStructuralValue(), Arg.getStructuralValueType());
      Out << 'E';
      return;
    case TemplateArgument::Template:
      Out << 'X';
      mangleTemplateName(Arg.getAsTemplate());
      return;
    case TemplateArgument::TemplateExpansion:
      Out << "Xp";
      mangleTemplateName(Arg.getAsTemplateOrTemplatePattern());
      return;
    case TemplateArgument::Expression:
      Out << 'Y';
      mangleExpr(Arg.getAsExpr());
      Out << 'E';
      return;
    case TemplateArgument::Pack:
      Out << 'P';
      for (const TemplateArgument &Elem : Arg.pack_elements())
        mangleTemplateArg(Elem);
      Out << 'E';
      return;
    }
  }

  void mangleTemplateArgs(ArrayRef<TemplateArgument> Args) {
    Out << 'T';
    for (const TemplateArgument &Arg : Args)
      mangleTemplateArg(Arg);
    Out << 'E';
  }

  //===--------------------------------------------------------------------===//
  // Dependent expression mangling (strictly [A-Za-z0-9_$])
  //===--------------------------------------------------------------------===//

  void mangleExpr(const Expr *E) {
    if (!E) {
      Out << "L0";
      return;
    }
    E = E->IgnoreParens();

    if (const auto *CE = dyn_cast<ConstantExpr>(E)) {
      mangleExpr(CE->getSubExpr());
      return;
    }
    if (const auto *EWC = dyn_cast<ExprWithCleanups>(E)) {
      mangleExpr(EWC->getSubExpr());
      return;
    }
    if (const auto *ICE = dyn_cast<ImplicitCastExpr>(E)) {
      mangleExpr(ICE->getSubExpr());
      return;
    }
    if (const auto *SNTTPE = dyn_cast<SubstNonTypeTemplateParmExpr>(E)) {
      mangleExpr(SNTTPE->getReplacement());
      return;
    }

    if (const auto *IL = dyn_cast<IntegerLiteral>(E)) {
      Out << "LI";
      mangleType(IL->getType());
      mangleAPIntUnsigned(IL->getValue());
      Out << '_';
      return;
    }
    if (const auto *BL = dyn_cast<CXXBoolLiteralExpr>(E)) {
      Out << (BL->getValue() ? "LB1" : "LB0");
      return;
    }
    if (const auto *CL = dyn_cast<CharacterLiteral>(E)) {
      Out << "LC";
      mangleType(CL->getType());
      Out << CL->getValue() << '_';
      return;
    }
    if (const auto *FL = dyn_cast<FloatingLiteral>(E)) {
      Out << "LF";
      mangleType(FL->getType());
      mangleAPFloatHex(FL->getValue());
      Out << '_';
      return;
    }
    if (isa<CXXNullPtrLiteralExpr>(E)) {
      Out << "LN";
      return;
    }
    if (const auto *DRE = dyn_cast<DeclRefExpr>(E)) {
      const ValueDecl *D = DRE->getDecl();
      if (const auto *NTTP = dyn_cast<NonTypeTemplateParmDecl>(D)) {
        Out << "LP" << NTTP->getDepth() << '_' << NTTP->getIndex() << '_';
        return;
      }
      Out << "LD";
      mangleDeclPath(D);
      Out << 'E';
      return;
    }
    if (const auto *UO = dyn_cast<UnaryOperator>(E)) {
      Out << "LU" << static_cast<unsigned>(UO->getOpcode()) << '_';
      mangleExpr(UO->getSubExpr());
      return;
    }
    if (const auto *BO = dyn_cast<BinaryOperator>(E)) {
      Out << "LO" << static_cast<unsigned>(BO->getOpcode()) << '_';
      mangleExpr(BO->getLHS());
      mangleExpr(BO->getRHS());
      return;
    }
    if (const auto *CO = dyn_cast<ConditionalOperator>(E)) {
      Out << "LQ";
      mangleExpr(CO->getCond());
      mangleExpr(CO->getTrueExpr());
      mangleExpr(CO->getFalseExpr());
      return;
    }
    if (const auto *CE = dyn_cast<CallExpr>(E)) {
      Out << "LK";
      mangleExpr(CE->getCallee());
      for (const Expr *Arg : CE->arguments())
        mangleExpr(Arg);
      Out << 'E';
      return;
    }
    if (const auto *EC = dyn_cast<ExplicitCastExpr>(E)) {
      Out << "LX";
      mangleType(EC->getTypeAsWritten());
      mangleExpr(EC->getSubExpr());
      return;
    }
    if (const auto *UETT = dyn_cast<UnaryExprOrTypeTraitExpr>(E)) {
      Out << "LT" << static_cast<unsigned>(UETT->getKind()) << '_';
      if (UETT->isArgumentType()) {
        Out << 'T';
        mangleType(UETT->getArgumentType());
      } else {
        Out << 'E';
        mangleExpr(UETT->getArgumentExpr());
      }
      return;
    }
    if (const auto *SOPE = dyn_cast<SizeOfPackExpr>(E)) {
      Out << "Ls";
      if (const NamedDecl *Pack = SOPE->getPack()) {
        if (const auto *TTP = dyn_cast<TemplateTypeParmDecl>(Pack))
          Out << TTP->getDepth() << '_' << TTP->getIndex() << '_';
        else if (const auto *NTTP = dyn_cast<NonTypeTemplateParmDecl>(Pack))
          Out << NTTP->getDepth() << '_' << NTTP->getIndex() << '_';
        else if (const auto *TTTP = dyn_cast<TemplateTemplateParmDecl>(Pack))
          Out << TTTP->getDepth() << '_' << TTTP->getIndex() << '_';
        else if (const IdentifierInfo *II = Pack->getIdentifier())
          mangleSourceName(II);
        else
          Out << "0_";
      } else {
        Out << "0_";
      }
      return;
    }
    if (const auto *ME = dyn_cast<MemberExpr>(E)) {
      Out << "LM";
      mangleExpr(ME->getBase());
      mangleUnqualifiedName(ME->getMemberDecl());
      return;
    }
    if (const auto *DSME = dyn_cast<CXXDependentScopeMemberExpr>(E)) {
      Out << "Lm";
      if (!DSME->isImplicitAccess())
        mangleExpr(DSME->getBase());
      else
        Out << "L0";
      DeclarationName DN = DSME->getMemberNameInfo().getName();
      if (const IdentifierInfo *II = DN.getAsIdentifierInfo())
        mangleSourceName(II);
      else if (DN.getNameKind() == DeclarationName::CXXOperatorName)
        mangleOperatorName(DN.getCXXOverloadedOperator());
      else
        Out << "0_";
      return;
    }
    if (const auto *DSDRE = dyn_cast<DependentScopeDeclRefExpr>(E)) {
      Out << "LdS";
      mangleNestedNameSpecifier(DSDRE->getQualifier());
      Out << 'E';
      DeclarationName DN = DSDRE->getDeclName();
      if (const IdentifierInfo *II = DN.getAsIdentifierInfo())
        mangleSourceName(II);
      else if (DN.getNameKind() == DeclarationName::CXXOperatorName)
        mangleOperatorName(DN.getCXXOverloadedOperator());
      else
        Out << "0_";
      return;
    }
    if (const auto *ULE = dyn_cast<UnresolvedLookupExpr>(E)) {
      Out << "Lu";
      DeclarationName DN = ULE->getName();
      if (const IdentifierInfo *II = DN.getAsIdentifierInfo())
        mangleSourceName(II);
      else if (DN.getNameKind() == DeclarationName::CXXOperatorName)
        mangleOperatorName(DN.getCXXOverloadedOperator());
      else
        Out << "0_";
      return;
    }
    if (const auto *PEE = dyn_cast<PackExpansionExpr>(E)) {
      Out << "Lp";
      mangleExpr(PEE->getPattern());
      return;
    }
    if (const auto *FE = dyn_cast<CXXFoldExpr>(E)) {
      Out << "Lf" << static_cast<unsigned>(FE->getOperator()) << '_';
      if (FE->getLHS())
        mangleExpr(FE->getLHS());
      else
        Out << "L0";
      if (FE->getRHS())
        mangleExpr(FE->getRHS());
      else
        Out << "L0";
      Out << 'E';
      return;
    }
    if (const auto *TE = dyn_cast<CXXTypeidExpr>(E)) {
      Out << "Li";
      if (TE->isTypeOperand()) {
        Out << 'T';
        mangleType(TE->getTypeOperand(getASTContext()));
      } else {
        Out << 'E';
        mangleExpr(TE->getExprOperand());
      }
      return;
    }
    if (const auto *ILE = dyn_cast<InitListExpr>(E)) {
      Out << "Ll";
      for (const Expr *Init : ILE->inits())
        mangleExpr(Init);
      Out << 'E';
      return;
    }
    if (const auto *CCE = dyn_cast<CXXConstructExpr>(E)) {
      Out << "Lc";
      mangleType(CCE->getType());
      for (const Expr *Arg : CCE->arguments())
        mangleExpr(Arg);
      Out << 'E';
      return;
    }
    if (const auto *UCE = dyn_cast<CXXUnresolvedConstructExpr>(E)) {
      Out << "Lc";
      mangleType(UCE->getTypeAsWritten());
      for (const Expr *Arg : UCE->arguments())
        mangleExpr(Arg);
      Out << 'E';
      return;
    }

    // Generic fallback for any other expression node: encode StmtClass and type.
    Out << "LE" << static_cast<unsigned>(E->getStmtClass()) << '_';
    if (!E->getType().isNull())
      mangleType(E->getType());
    else
      Out << 'v';
  }

  //===--------------------------------------------------------------------===//
  // Type mangling (docs/nocturne-cxx-abi.md §5.2)
  //===--------------------------------------------------------------------===//

  void mangleQualifiers(Qualifiers Quals) {
    bool HasConst = Quals.hasConst();
    bool HasVolatile = Quals.hasVolatile();
    bool HasRestrict = Quals.hasRestrict();
    LangAS AS = Quals.getAddressSpace();
    bool HasAS = (AS != LangAS::Default);

    if (!HasConst && !HasVolatile && !HasRestrict && !HasAS)
      return;

    // Q <cv> _ (terminated by '_' so const void* + int cannot collide with
    // const volatile int*)
    Out << 'Q';
    if (HasConst)
      Out << 'c';
    if (HasVolatile)
      Out << 'v';
    if (HasRestrict)
      Out << 'r';
    if (HasAS) {
      if (isTargetAddressSpace(AS))
        Out << 'a' << toTargetAddressSpace(AS);
      else
        Out << 'A' << static_cast<unsigned>(AS);
    }
    Out << '_';
  }

  void mangleBuiltinType(const BuiltinType *T) {
    if (NormalizeIntegers && T->isInteger() &&
        T->getKind() != BuiltinType::Bool) {
      uint64_t Bits = getASTContext().getTypeSize(T);
      Out << (T->isSignedInteger() ? "Di" : "Du") << Bits << '_';
      return;
    }

    switch (T->getKind()) {
    case BuiltinType::Void:      Out << 'v';   return;
    case BuiltinType::Bool:      Out << 'b';   return;
    case BuiltinType::Char_S:
    case BuiltinType::Char_U:    Out << 'c';   return;
    case BuiltinType::SChar:     Out << 'a';   return;
    case BuiltinType::UChar:     Out << 'h';   return;
    case BuiltinType::Short:     Out << 's';   return;
    case BuiltinType::UShort:    Out << 't';   return;
    case BuiltinType::Int:       Out << 'i';   return;
    case BuiltinType::UInt:      Out << 'j';   return;
    case BuiltinType::Long:      Out << 'l';   return;
    case BuiltinType::ULong:     Out << 'm';   return;
    case BuiltinType::LongLong:  Out << 'x';   return;
    case BuiltinType::ULongLong: Out << 'y';   return;
    case BuiltinType::Int128:    Out << 'n';   return;
    case BuiltinType::UInt128:   Out << 'o';   return;
    case BuiltinType::WChar_S:
    case BuiltinType::WChar_U:   Out << 'w';   return;
    case BuiltinType::Char8:     Out << "u8";  return;
    case BuiltinType::Char16:    Out << "u16"; return;
    case BuiltinType::Char32:    Out << "u32"; return;
    case BuiltinType::Float:     Out << 'f';   return;
    case BuiltinType::Double:    Out << 'd';   return;
    case BuiltinType::LongDouble: Out << 'e';  return;
    case BuiltinType::Float16:   Out << "f16"; return;
    case BuiltinType::Half:      Out << "Dh";  return;
    case BuiltinType::BFloat16:  Out << "Db";  return;
    case BuiltinType::Float128:  Out << "Df";  return;
    case BuiltinType::Ibm128:    Out << "Dm";  return;
    case BuiltinType::NullPtr:   Out << "Dn";  return;
    case BuiltinType::Dependent: Out << "Dd";  return;
    default:
      Out << "DO" << static_cast<unsigned>(T->getKind()) << '_';
      return;
    }
  }

  void mangleType(QualType T) {
    if (T.isNull()) {
      Out << 'v';
      return;
    }

    // Canonicalize so typedefs, ParenType, AttributedType, DecayedType,
    // UsingType, SubstTemplateTypeParmType, etc. resolve to canonical types.
    QualType Canon = getASTContext().getCanonicalType(T);
    SplitQualType Split = Canon.split();
    mangleQualifiers(Split.Quals);

    const Type *Ty = Split.Ty;
    switch (Ty->getTypeClass()) {
    case Type::Builtin:
      mangleBuiltinType(cast<BuiltinType>(Ty));
      return;

    case Type::Pointer:
      Out << 'P';
      mangleType(cast<PointerType>(Ty)->getPointeeType());
      return;

    case Type::LValueReference:
      Out << 'R';
      mangleType(cast<LValueReferenceType>(Ty)->getPointeeType());
      return;

    case Type::RValueReference:
      Out << 'O';
      mangleType(cast<RValueReferenceType>(Ty)->getPointeeType());
      return;

    case Type::MemberPointer: {
      const auto *MPT = cast<MemberPointerType>(Ty);
      Out << 'M';
      NestedNameSpecifier Qual = MPT->getQualifier();
      if (Qual && Qual.getKind() == NestedNameSpecifier::Kind::Type) {
        mangleType(QualType(Qual.getAsType(), 0));
      } else if (const CXXRecordDecl *RD = MPT->getMostRecentCXXRecordDecl()) {
        Out << 'C';
        mangleTypePath(RD);
      } else {
        Out << 'v';
      }
      mangleType(MPT->getPointeeType());
      return;
    }

    case Type::ConstantArray:
    case Type::ArrayParameter: {
      const auto *CAT = cast<ConstantArrayType>(Ty);
      Out << 'A';
      mangleAPIntUnsigned(CAT->getSize());
      Out << '_';
      mangleType(CAT->getElementType());
      return;
    }

    case Type::IncompleteArray:
      Out << "A_";
      mangleType(cast<IncompleteArrayType>(Ty)->getElementType());
      return;

    case Type::VariableArray:
      Out << "AV_";
      mangleType(cast<VariableArrayType>(Ty)->getElementType());
      return;

    case Type::DependentSizedArray: {
      const auto *DSAT = cast<DependentSizedArrayType>(Ty);
      Out << "AD";
      mangleExpr(DSAT->getSizeExpr());
      Out << '_';
      mangleType(DSAT->getElementType());
      return;
    }

    case Type::FunctionProto: {
      const auto *FPT = cast<FunctionProtoType>(Ty);
      Out << 'G';
      mangleType(FPT->getReturnType());
      mangleFunctionSignature(FPT);
      return;
    }

    case Type::FunctionNoProto: {
      const auto *FNPT = cast<FunctionNoProtoType>(Ty);
      Out << 'G';
      mangleType(FNPT->getReturnType());
      Out << "FE";
      return;
    }

    case Type::Record:
    case Type::Enum: {
      const auto *TT = cast<TagType>(Ty);
      Out << 'C';
      mangleTypePath(TT->getDecl());
      return;
    }

    case Type::InjectedClassName: {
      const auto *ICNT = cast<InjectedClassNameType>(Ty);
      Out << 'C';
      mangleTypePath(ICNT->getDecl());
      ArrayRef<TemplateArgument> Args = ICNT->getTemplateArgs(getASTContext());
      if (!Args.empty())
        mangleTemplateArgs(Args);
      return;
    }

    case Type::TemplateSpecialization: {
      const auto *TST = cast<TemplateSpecializationType>(Ty);
      Out << "Ds";
      mangleTemplateName(TST->getTemplateName());
      mangleTemplateArgs(TST->template_arguments());
      return;
    }

    case Type::DependentName: {
      const auto *DNT = cast<DependentNameType>(Ty);
      Out << "DN";
      mangleNestedNameSpecifier(DNT->getQualifier());
      Out << '_';
      mangleSourceName(DNT->getIdentifier());
      Out << 'E';
      return;
    }

    case Type::TemplateTypeParm: {
      const auto *TTPT = cast<TemplateTypeParmType>(Ty);
      Out << "Dt" << TTPT->getDepth() << '_' << TTPT->getIndex() << '_';
      return;
    }

    case Type::Auto: {
      const auto *AT = cast<AutoType>(Ty);
      if (AT->isDeduced() && !AT->getDeducedType().isNull()) {
        mangleType(AT->getDeducedType());
        return;
      }
      Out << (AT->isDecltypeAuto() ? "Dc" : "Da");
      if (AT->isConstrained()) {
        Out << 'C';
        if (const TemplateDecl *CD = AT->getTypeConstraintConcept())
          mangleDeclPath(CD);
        if (!AT->getTypeConstraintArguments().empty())
          mangleTemplateArgs(AT->getTypeConstraintArguments());
        Out << 'E';
      }
      return;
    }

    case Type::DeducedTemplateSpecialization: {
      const auto *DTST = cast<DeducedTemplateSpecializationType>(Ty);
      if (DTST->isDeduced() && !DTST->getDeducedType().isNull()) {
        mangleType(DTST->getDeducedType());
        return;
      }
      Out << "DT";
      mangleTemplateName(DTST->getTemplateName());
      Out << 'E';
      return;
    }

    case Type::Decltype: {
      const auto *DT = cast<DecltypeType>(Ty);
      if (!DT->isDependentType() && !DT->getUnderlyingType().isNull()) {
        mangleType(DT->getUnderlyingType());
        return;
      }
      Out << "DL";
      mangleExpr(DT->getUnderlyingExpr());
      Out << 'E';
      return;
    }

    case Type::TypeOfExpr: {
      const auto *TOE = cast<TypeOfExprType>(Ty);
      Out << "DL";
      mangleExpr(TOE->getUnderlyingExpr());
      Out << 'E';
      return;
    }

    case Type::TypeOf:
      mangleType(cast<TypeOfType>(Ty)->getUnmodifiedType());
      return;

    case Type::PackExpansion:
      Out << "Dp";
      mangleType(cast<PackExpansionType>(Ty)->getPattern());
      return;

    case Type::PackIndexing: {
      const auto *PIT = cast<PackIndexingType>(Ty);
      if (PIT->hasSelectedType()) {
        mangleType(PIT->getSelectedType());
        return;
      }
      Out << "DI";
      mangleType(PIT->getPattern());
      mangleExpr(PIT->getIndexExpr());
      Out << 'E';
      return;
    }

    case Type::SubstTemplateTypeParmPack: {
      const auto *SP = cast<SubstTemplateTypeParmPackType>(Ty);
      Out << "DP" << SP->getIndex() << '_';
      return;
    }

    case Type::SubstBuiltinTemplatePack: {
      const auto *SP = cast<SubstBuiltinTemplatePackType>(Ty);
      Out << "DBP";
      mangleTemplateArg(SP->getArgumentPack());
      Out << 'E';
      return;
    }

    case Type::Vector:
    case Type::ExtVector: {
      const auto *VT = cast<VectorType>(Ty);
      Out << 'V' << VT->getNumElements() << '_';
      mangleType(VT->getElementType());
      return;
    }

    case Type::DependentVector: {
      const auto *DVT = cast<DependentVectorType>(Ty);
      Out << "VD";
      mangleExpr(DVT->getSizeExpr());
      Out << '_';
      mangleType(DVT->getElementType());
      return;
    }

    case Type::DependentSizedExtVector: {
      const auto *DSEVT = cast<DependentSizedExtVectorType>(Ty);
      Out << "VE";
      mangleExpr(DSEVT->getSizeExpr());
      Out << '_';
      mangleType(DSEVT->getElementType());
      return;
    }

    case Type::BitInt: {
      const auto *BIT = cast<BitIntType>(Ty);
      Out << 'B' << (BIT->isUnsigned() ? 'u' : 's') << BIT->getNumBits() << '_';
      return;
    }

    case Type::DependentBitInt: {
      const auto *DBIT = cast<DependentBitIntType>(Ty);
      Out << "BD" << (DBIT->isUnsigned() ? 'u' : 's');
      mangleExpr(DBIT->getNumBitsExpr());
      Out << '_';
      return;
    }

    case Type::Complex:
      Out << "DK";
      mangleType(cast<ComplexType>(Ty)->getElementType());
      return;

    case Type::Atomic:
      Out << "DA";
      mangleType(cast<AtomicType>(Ty)->getValueType());
      return;

    case Type::BlockPointer:
      Out << "DB";
      mangleType(cast<BlockPointerType>(Ty)->getPointeeType());
      return;

    case Type::ConstantMatrix: {
      const auto *CMT = cast<ConstantMatrixType>(Ty);
      Out << "DM" << CMT->getNumRows() << '_' << CMT->getNumColumns() << '_';
      mangleType(CMT->getElementType());
      return;
    }

    case Type::DependentSizedMatrix: {
      const auto *DSMT = cast<DependentSizedMatrixType>(Ty);
      Out << "DMd";
      mangleExpr(DSMT->getRowExpr());
      Out << '_';
      mangleExpr(DSMT->getColumnExpr());
      Out << '_';
      mangleType(DSMT->getElementType());
      return;
    }

    case Type::DependentAddressSpace: {
      const auto *DAST = cast<DependentAddressSpaceType>(Ty);
      Out << "DS";
      mangleExpr(DAST->getAddrSpaceExpr());
      Out << '_';
      mangleType(DAST->getPointeeType());
      return;
    }

    case Type::UnaryTransform: {
      const auto *UTT = cast<UnaryTransformType>(Ty);
      Out << "DU" << static_cast<unsigned>(UTT->getUTTKind()) << '_';
      mangleType(UTT->getBaseType());
      return;
    }

    case Type::UnresolvedUsing: {
      const auto *UUT = cast<UnresolvedUsingType>(Ty);
      Out << "DY";
      mangleDeclPath(UUT->getDecl());
      Out << 'E';
      return;
    }

    case Type::Pipe: {
      const auto *PT = cast<PipeType>(Ty);
      Out << "Dq" << (PT->isReadOnly() ? 'r' : 'w');
      mangleType(PT->getElementType());
      return;
    }

    case Type::OverflowBehavior: {
      const auto *OBT = cast<OverflowBehaviorType>(Ty);
      Out << "Do" << (OBT->isWrapKind() ? 'w' : 't');
      mangleType(OBT->getUnderlyingType());
      return;
    }

    case Type::ObjCInterface:
      Out << "DOI";
      mangleSourceName(cast<ObjCInterfaceType>(Ty)->getDecl()->getName());
      return;

    case Type::ObjCObject:
      Out << "DOO";
      mangleType(cast<ObjCObjectType>(Ty)->getBaseType());
      return;

    case Type::ObjCObjectPointer:
      Out << 'P';
      mangleType(cast<ObjCObjectPointerType>(Ty)->getPointeeType());
      return;

    case Type::HLSLAttributedResource:
    case Type::HLSLInlineSpirv:
      Out << "DX" << static_cast<unsigned>(Ty->getTypeClass()) << '_';
      return;

    // NeverCanonical sugar types are already stripped by getCanonicalType(),
    // handle defensively by desugaring if one ever appears.
    case Type::Typedef:
    case Type::Using:
    case Type::Paren:
    case Type::MacroQualified:
    case Type::Adjusted:
    case Type::Decayed:
    case Type::Attributed:
    case Type::BTFTagAttributed:
    case Type::SubstTemplateTypeParm:
    case Type::ObjCTypeParam:
    case Type::CountAttributed:
    case Type::PredefinedSugar:
      mangleType(Ty->getCanonicalTypeInternal());
      return;
    }
    llvm_unreachable("Unhandled Type::TypeClass");
  }

  //===--------------------------------------------------------------------===//
  // Thunk offset helpers (docs/nocturne-cxx-abi.md §5.1)
  //===--------------------------------------------------------------------===//

  void mangleThisAdjustment(const ThisAdjustment &Adj) {
    int64_t VCallOff = getVCallOffsetOffset(Adj);
    if (VCallOff != 0) {
      Out << 'v';
      mangleSignedInt(Adj.NonVirtual);
      Out << '_';
      mangleSignedInt(VCallOff);
    } else {
      Out << 'h';
      mangleSignedInt(Adj.NonVirtual);
    }
  }

  void mangleReturnAdjustment(const ReturnAdjustment &Adj) {
    int64_t VBaseOff = getVBaseOffsetOffset(Adj);
    if (VBaseOff != 0) {
      Out << 'v';
      mangleSignedInt(Adj.NonVirtual);
      Out << '_';
      mangleSignedInt(VBaseOff);
    } else {
      Out << 'h';
      mangleSignedInt(Adj.NonVirtual);
    }
  }
};

} // end anonymous namespace

//===----------------------------------------------------------------------===//
// NocturneMangleContextImpl methods
//===----------------------------------------------------------------------===//

bool NocturneMangleContextImpl::shouldMangleCXXName(const NamedDecl *D) {
  if (const auto *FD = dyn_cast<FunctionDecl>(D)) {
    if (FD->hasAttr<OverloadableAttr>())
      return true;

    if (FD->isMain())
      return false;

    LanguageLinkage L = FD->getLanguageLinkage();
    if (!FD->getDeclName().isIdentifier() || L == CXXLanguageLinkage)
      return true;

    if (L == CLanguageLinkage)
      return false;
  }

  if (!getASTContext().getLangOpts().CPlusPlus)
    return false;

  if (const auto *VD = dyn_cast<VarDecl>(D)) {
    if (isa<DecompositionDecl>(VD))
      return true;

    if (VD->isExternC())
      return false;

    const DeclContext *DC = getEffectiveDeclContext(D);
    if (DC->isTranslationUnit() && D->getFormalLinkage() != Linkage::Internal &&
        !isa<VarTemplateSpecializationDecl>(VD) &&
        !VD->getOwningModuleForLinkage())
      return false;
  }

  return true;
}

void NocturneMangleContextImpl::mangleCXXName(GlobalDecl GD, raw_ostream &Out) {
  const auto *ND = cast<NamedDecl>(GD.getDecl());

  if (const auto *VD = dyn_cast<VarDecl>(ND)) {
    if (VD->hasGlobalStorage()) {
      switch (GD.getDynamicInitKind()) {
      case DynamicInitKind::NoStub:
        break;
      case DynamicInitKind::Initializer:
        mangleDynamicInitializer(VD, Out);
        return;
      case DynamicInitKind::AtExit:
      case DynamicInitKind::GlobalArrayDestructor:
        mangleDynamicAtExitDestructor(VD, Out);
        return;
      }
    }
  }

  if (!shouldMangleCXXName(ND)) {
    assert(ND->getIdentifier() && "Unmangled decl must have an identifier");
    Out << ND->getIdentifier()->getName();
    return;
  }

  NocturneNameMangler Mangler(*this, Out);
  Out << "_N";
  Mangler.mangleEncoding(GD);
}

void NocturneMangleContextImpl::mangleThunk(const CXXMethodDecl *MD,
                                            const ThunkInfo &Thunk,
                                            bool ElideOverrideInfo,
                                            raw_ostream &Out) {
  // _NTH <this-adj> [ _R <ret-adj> ] _ <target>
  NocturneNameMangler Mangler(*this, Out);
  Out << "_NTH";
  Mangler.mangleThisAdjustment(Thunk.This);
  if (!Thunk.Return.isEmpty()) {
    Out << "_R";
    Mangler.mangleReturnAdjustment(Thunk.Return);
  }
  Out << '_';
  Mangler.mangleEncoding(GlobalDecl(MD));
}

void NocturneMangleContextImpl::mangleCXXDtorThunk(const CXXDestructorDecl *DD,
                                                   CXXDtorType Type,
                                                   const ThunkInfo &Thunk,
                                                   bool ElideOverrideInfo,
                                                   raw_ostream &Out) {
  // _NTH <this-adj> [ _R <ret-adj> ] _ <target>
  NocturneNameMangler Mangler(*this, Out);
  Out << "_NTH";
  Mangler.mangleThisAdjustment(Thunk.This);
  if (!Thunk.Return.isEmpty()) {
    Out << "_R";
    Mangler.mangleReturnAdjustment(Thunk.Return);
  }
  Out << '_';
  Mangler.mangleEncoding(GlobalDecl(DD, Type));
}

void NocturneMangleContextImpl::mangleReferenceTemporary(
    const VarDecl *D, unsigned ManglingNumber, raw_ostream &Out) {
  // _NRT <scope> <name> _ <index>
  NocturneNameMangler Mangler(*this, Out);
  Out << "_NRT";
  Mangler.mangleDeclPath(D);
  Out << '_' << ManglingNumber;
}

void NocturneMangleContextImpl::mangleCXXVTable(const CXXRecordDecl *RD,
                                                raw_ostream &Out) {
  // _NVT <type-path>
  NocturneNameMangler Mangler(*this, Out);
  Out << "_NVT";
  Mangler.mangleTypePath(RD);
}

void NocturneMangleContextImpl::mangleCXXCtorVTable(const CXXRecordDecl *RD,
                                                    int64_t Offset,
                                                    const CXXRecordDecl *Type,
                                                    raw_ostream &Out) {
  // _NVC <derived-path> _ <offset> _ <base-path>
  NocturneNameMangler Mangler(*this, Out);
  Out << "_NVC";
  Mangler.mangleTypePath(RD);
  Out << '_';
  Mangler.mangleSignedInt(Offset);
  Out << '_';
  Mangler.mangleTypePath(Type);
}

void NocturneMangleContextImpl::mangleCXXVTT(const CXXRecordDecl *RD,
                                             raw_ostream &Out) {
  // _NVU <type-path>
  NocturneNameMangler Mangler(*this, Out);
  Out << "_NVU";
  Mangler.mangleTypePath(RD);
}

void NocturneMangleContextImpl::mangleCXXRTTI(QualType T, raw_ostream &Out) {
  // _NTI <type>
  NocturneNameMangler Mangler(*this, Out);
  Out << "_NTI";
  Mangler.mangleType(T);
}

void NocturneMangleContextImpl::mangleCXXRTTIBaseArray(const CXXRecordDecl *RD,
                                                       raw_ostream &Out) {
  // _NTB <type-path>
  NocturneNameMangler Mangler(*this, Out);
  Out << "_NTB";
  Mangler.mangleTypePath(RD);
}

void NocturneMangleContextImpl::mangleCXXRTTIName(QualType T, raw_ostream &Out,
                                                  bool NormalizeIntegers) {
  // _NTS <type> (docs/nocturne-cxx-abi.md §5.1).
  NocturneNameMangler Mangler(*this, Out, NormalizeIntegers);
  Out << "_NTS";
  Mangler.mangleType(T);
}

void NocturneMangleContextImpl::mangleCanonicalTypeName(
    QualType T, raw_ostream &Out, bool NormalizeIntegers) {
  NocturneNameMangler Mangler(*this, Out, NormalizeIntegers);
  Mangler.mangleType(T);
}

void NocturneMangleContextImpl::mangleStringLiteral(const StringLiteral *,
                                                    raw_ostream &) {
  llvm_unreachable("Nocturne ABI does not mangle string literals");
}

void NocturneMangleContextImpl::mangleStaticGuardVariable(const VarDecl *D,
                                                          raw_ostream &Out) {
  // _NGV <scope> <name>
  NocturneNameMangler Mangler(*this, Out);
  Out << "_NGV";
  Mangler.mangleDeclPath(D);
}

void NocturneMangleContextImpl::mangleDynamicInitializer(const VarDecl *D,
                                                         raw_ostream &Out) {
  // _NDI <scope> <name>
  NocturneNameMangler Mangler(*this, Out);
  Out << "_NDI";
  Mangler.mangleDeclPath(D);
}

void NocturneMangleContextImpl::mangleDynamicAtExitDestructor(
    const VarDecl *D, raw_ostream &Out) {
  // _NDD <scope> <name>
  NocturneNameMangler Mangler(*this, Out);
  Out << "_NDD";
  Mangler.mangleDeclPath(D);
}

void NocturneMangleContextImpl::mangleSEHFilterExpression(
    GlobalDecl EnclosingDecl, raw_ostream &Out) {
  NocturneNameMangler Mangler(*this, Out);
  Out << "_NSEHF_";
  Mangler.mangleEncoding(EnclosingDecl);
}

void NocturneMangleContextImpl::mangleSEHFinallyBlock(GlobalDecl EnclosingDecl,
                                                     raw_ostream &Out) {
  NocturneNameMangler Mangler(*this, Out);
  Out << "_NSEHB_";
  Mangler.mangleEncoding(EnclosingDecl);
}

void NocturneMangleContextImpl::mangleThreadLocalInit(const VarDecl *D,
                                                      raw_ostream &Out) {
  // _NTLI <scope> <name>
  NocturneNameMangler Mangler(*this, Out);
  Out << "_NTLI";
  Mangler.mangleDeclPath(D);
}

void NocturneMangleContextImpl::mangleThreadLocalWrapper(const VarDecl *D,
                                                         raw_ostream &Out) {
  // _NTLW <scope> <name>
  NocturneNameMangler Mangler(*this, Out);
  Out << "_NTLW";
  Mangler.mangleDeclPath(D);
}

void NocturneMangleContextImpl::mangleLambdaSig(const CXXRecordDecl *Lambda,
                                                raw_ostream &Out) {
  NocturneNameMangler Mangler(*this, Out);
  Mangler.mangleLambdaSignature(Lambda);
}

void NocturneMangleContextImpl::mangleModuleInitializer(const Module *M,
                                                        raw_ostream &Out) {
  // _NMI <module-name>
  NocturneNameMangler Mangler(*this, Out);
  Out << "_NMI";
  Mangler.mangleModuleName(M);
}

NocturneMangleContext *
NocturneMangleContext::create(ASTContext &Context, DiagnosticsEngine &Diags,
                              bool IsAux) {
  return new NocturneMangleContextImpl(Context, Diags, IsAux);
}
