//===--- NocturneMangle.cpp - Nocturne OS Native C++ Name Mangler ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Implements the 100% native Nocturne C++ ABI `$`-delimited word-tagged name
// mangling scheme specified in docs/nocturne-cxx-abi.md §5.
//
// All mangled symbols begin with `N$` (never `_Z` or `?`), use self-describing
// `$`-delimited words instead of length-prefixed identifiers or single/two-
// letter codes, escape literal `$` inside source identifiers as `$$`, and use
// single `$ctor` / `$dtor` entries (no C1/C2 or D0/D1/D2 variants).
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

static bool isPlainIdentChar(unsigned char C) {
  return (C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z') ||
         (C >= '0' && C <= '9') || C == '_' || C >= 0x80;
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
  void mangleCXXVBaseTable(const CXXRecordDecl *RD, uint64_t SubIndex,
                           raw_ostream &Out) override;
  void mangleCXXVCallTable(const CXXRecordDecl *RD, uint64_t SubIndex,
                           raw_ostream &Out) override;
  void mangleCXXSubVTableArray(const CXXRecordDecl *RD,
                               raw_ostream &Out) override;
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

/// Core recursive Nocturne `$`-delimited word-tagged name mangler.
class NocturneNameMangler {
  NocturneMangleContextImpl &Context;
  raw_ostream &Out;
  bool NormalizeIntegers = false;

  ASTContext &getASTContext() const { return Context.getASTContext(); }

public:
  NocturneNameMangler(NocturneMangleContextImpl &C, raw_ostream &Out,
                      bool NormalizeIntegers = false)
      : Context(C), Out(Out), NormalizeIntegers(NormalizeIntegers) {}

  //===--------------------------------------------------------------------===//
  // Low-level identifier and integer helpers (no length prefixes)
  //===--------------------------------------------------------------------===//

  /// Emits a source identifier with any literal `$` escaped as `$$`.
  /// Non-identifier ASCII punctuation (if ever encountered in synthetic names)
  /// is encoded as `_xHH_`.
  void mangleIdent(StringRef Name) {
    for (unsigned char C : Name) {
      if (C == '$') {
        Out << "$$";
      } else if (isPlainIdentChar(C)) {
        Out << static_cast<char>(C);
      } else {
        Out << "_x"
            << llvm::hexdigit((C >> 4) & 0xF, /*LowerCase=*/false)
            << llvm::hexdigit(C & 0xF, /*LowerCase=*/false) << '_';
      }
    }
  }

  void mangleIdent(const IdentifierInfo *II) {
    assert(II && "Expected non-null IdentifierInfo");
    mangleIdent(II->getName());
  }

  void mangleSignedInt(int64_t V) {
    if (V < 0) {
      Out << "neg";
      // Avoid signed overflow UB on INT64_MIN.
      uint64_t Mag = ~static_cast<uint64_t>(V) + 1ULL;
      Out << Mag;
    } else {
      Out << static_cast<uint64_t>(V);
    }
  }

  void mangleAPSInt(const llvm::APSInt &Val) {
    SmallString<32> Buf;
    if (Val.isSigned() && Val.isNegative()) {
      Out << "neg";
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
    bool First = true;
    while (!S.empty()) {
      size_t Dot = S.find('.');
      size_t Colon = S.find(':');
      size_t Pos = std::min(Dot, Colon);
      StringRef Part = (Pos == StringRef::npos) ? S : S.substr(0, Pos);
      if (!Part.empty()) {
        if (!First)
          Out << '$';
        First = false;
        mangleIdent(Part);
      }
      if (Pos == StringRef::npos)
        break;
      if (S[Pos] == ':') {
        Out << "$part";
        First = false;
      }
      S = S.substr(Pos + 1);
    }
  }

  //===--------------------------------------------------------------------===//
  // Scope and path mangling (docs/nocturne-cxx-abi.md §5.2)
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
      DC = getEffectiveParentContext(DC);
    }
    std::reverse(Chain.begin(), Chain.end());
  }

  void mangleScopeElement(const DeclContext *DC) {
    if (const auto *NS = dyn_cast<NamespaceDecl>(DC)) {
      if (NS->isAnonymousNamespace())
        Out << "anon";
      else
        mangleIdent(NS->getIdentifier());
      return;
    }

    if (const auto *RD = dyn_cast<CXXRecordDecl>(DC)) {
      mangleTagComponent(RD);
      return;
    }

    if (const auto *RD = dyn_cast<RecordDecl>(DC)) {
      mangleTagComponent(RD);
      return;
    }

    if (const auto *ED = dyn_cast<EnumDecl>(DC)) {
      mangleTagComponent(ED);
      return;
    }

    if (const auto *FD = dyn_cast<FunctionDecl>(DC)) {
      // Local function scope: loc$<fn-encoding>$end
      Out << "loc$";
      GlobalDecl EnclosingGD;
      if (const auto *CD = dyn_cast<CXXConstructorDecl>(FD))
        EnclosingGD = GlobalDecl(CD, Ctor_Complete);
      else if (const auto *DD = dyn_cast<CXXDestructorDecl>(FD))
        EnclosingGD = GlobalDecl(DD, Dtor_Unified);
      else
        EnclosingGD = GlobalDecl(FD);
      mangleEncoding(EnclosingGD);
      Out << "$end";
      return;
    }

    if (const auto *BD = dyn_cast<BlockDecl>(DC)) {
      Out << "blk$" << Context.getBlockId(BD, /*Local=*/true);
      return;
    }

    if (const auto *ND = dyn_cast<NamedDecl>(DC)) {
      if (const IdentifierInfo *II = ND->getIdentifier())
        mangleIdent(II);
    }
  }

  /// Emits `$`-delimited scope prefix; returns true if at least one component
  /// was emitted (so caller knows whether to emit a `$` before the entity).
  bool mangleScopePrefix(const DeclContext *DC,
                         const Module *OwningMod = nullptr,
                         const Decl *LambdaCtxDecl = nullptr) {
    SmallVector<const DeclContext *, 8> Chain;
    collectScopeChain(DC, Chain);

    bool HasModule = OwningMod && !OwningMod->isGlobalModule();
    bool HasLambdaCtx =
        LambdaCtxDecl && (isa<VarDecl>(LambdaCtxDecl) ||
                          isa<FieldDecl>(LambdaCtxDecl) ||
                          isa<ParmVarDecl>(LambdaCtxDecl));

    if (Chain.empty() && !HasModule && !HasLambdaCtx)
      return false;

    bool Emitted = false;
    auto Sep = [&]() {
      if (Emitted)
        Out << '$';
      Emitted = true;
    };

    if (HasModule) {
      Sep();
      Out << "mod$";
      mangleModuleName(OwningMod);
      Out << "$end";
    }

    for (const DeclContext *Elem : Chain) {
      Sep();
      mangleScopeElement(Elem);
    }

    if (HasLambdaCtx) {
      if (const auto *ND = dyn_cast<NamedDecl>(LambdaCtxDecl)) {
        Sep();
        Out << "lctx$";
        if (const IdentifierInfo *II = ND->getIdentifier())
          mangleIdent(II);
        else
          Out << '0';
      }
    }

    return Emitted;
  }

  void mangleLambdaSignature(const CXXRecordDecl *Lambda) {
    const CXXMethodDecl *CallOp = Lambda->getLambdaCallOperator();
    if (!CallOp) {
      Out << "void";
      return;
    }

    bool First = true;
    auto Sep = [&]() {
      if (!First)
        Out << '$';
      First = false;
    };

    // Generic lambda template parameters if present.
    if (const FunctionTemplateDecl *FTD =
            CallOp->getDescribedFunctionTemplate()) {
      if (const TemplateParameterList *TPL = FTD->getTemplateParameters()) {
        Sep();
        Out << "gtpl";
        for (const NamedDecl *Param : *TPL) {
          Out << '$';
          if (const auto *TTP = dyn_cast<TemplateTypeParmDecl>(Param)) {
            Out << (TTP->isParameterPack() ? "tpack" : "tparm");
          } else if (const auto *NTTP =
                         dyn_cast<NonTypeTemplateParmDecl>(Param)) {
            Out << (NTTP->isParameterPack() ? "vpack$" : "vparm$");
            mangleType(NTTP->getType());
          } else if (const auto *TTTP =
                         dyn_cast<TemplateTemplateParmDecl>(Param)) {
            Out << (TTTP->isParameterPack() ? "ttpack" : "ttparm");
          }
        }
        Out << "$end";
      }
    }

    if (CallOp->param_empty() && !CallOp->isVariadic()) {
      if (First)
        Out << "void";
      return;
    }

    for (const ParmVarDecl *PVD : CallOp->parameters()) {
      Sep();
      mangleType(PVD->getType());
    }
    if (CallOp->isVariadic()) {
      Sep();
      Out << "var";
    }
  }

  void mangleLambdaComponent(const CXXRecordDecl *Lambda) {
    assert(Lambda->isLambda());
    // lam$<index>$<sig>$end (docs/nocturne-cxx-abi.md §5.2)
    Out << "lam$";
    unsigned Num = Lambda->getLambdaManglingNumber();
    if (!Num)
      Num = Context.getAnonymousStructId(Lambda);
    Out << Num << '$';
    mangleLambdaSignature(Lambda);
    Out << "$end";
  }

  void mangleTagComponent(const TagDecl *TD) {
    if (const auto *CXXRD = dyn_cast<CXXRecordDecl>(TD)) {
      if (CXXRD->isLambda()) {
        mangleLambdaComponent(CXXRD);
        return;
      }
    }

    if (const IdentifierInfo *II = TD->getIdentifier()) {
      mangleIdent(II);
    } else if (const TypedefNameDecl *TND = TD->getTypedefNameForAnonDecl()) {
      mangleIdent(TND->getIdentifier());
    } else if (const auto *RD = dyn_cast<RecordDecl>(TD)) {
      if (const FieldDecl *FirstField = RD->findFirstNamedDataMember()) {
        Out << "anon_rec$";
        mangleIdent(FirstField->getIdentifier());
      } else {
        Out << "anon_tag$" << Context.getAnonymousStructId(TD);
      }
    } else {
      Out << "anon_tag$" << Context.getAnonymousStructId(TD);
    }

    if (const auto *CTSD = dyn_cast<ClassTemplateSpecializationDecl>(TD))
      mangleTemplateArgs(CTSD->getTemplateArgs().asArray());

    unsigned Disc = 0;
    if (getEffectiveDeclContext(TD)->isFunctionOrMethod() &&
        Context.getNextDiscriminator(TD, Disc)) {
      Out << "$d$" << Disc;
    }
  }

  /// Mangles `<type-path>` for a record/enum: `<scope>$<tag-component>`.
  void mangleTypePath(const TagDecl *TD) {
    const Decl *LambdaCtx = nullptr;
    if (const auto *CXXRD = dyn_cast<CXXRecordDecl>(TD))
      if (CXXRD->isLambda())
        LambdaCtx = CXXRD->getLambdaContextDecl();
    if (mangleScopePrefix(getEffectiveDeclContext(TD),
                          TD->getOwningModuleForLinkage(), LambdaCtx))
      Out << '$';
    mangleTagComponent(TD);
  }

  /// Mangles overloaded operator explicit word per docs/nocturne-cxx-abi.md §5.2.
  void mangleOperatorName(OverloadedOperatorKind Op, bool IsUnary = false) {
    switch (Op) {
    case OO_New:                 Out << "op_new"; return;
    case OO_Array_New:           Out << "op_new_arr"; return;
    case OO_Delete:              Out << "op_del"; return;
    case OO_Array_Delete:        Out << "op_del_arr"; return;
    case OO_Plus:                Out << (IsUnary ? "op_pos" : "op_add"); return;
    case OO_Minus:               Out << (IsUnary ? "op_neg" : "op_sub"); return;
    case OO_Star:                Out << (IsUnary ? "op_deref" : "op_mul"); return;
    case OO_Slash:               Out << "op_div"; return;
    case OO_Percent:             Out << "op_mod"; return;
    case OO_Amp:                 Out << (IsUnary ? "op_addr" : "op_bitand"); return;
    case OO_Pipe:                Out << "op_bitor"; return;
    case OO_Caret:               Out << "op_bitxor"; return;
    case OO_Tilde:               Out << "op_bitnot"; return;
    case OO_Exclaim:             Out << "op_not"; return;
    case OO_Equal:               Out << "op_assign"; return;
    case OO_PlusEqual:           Out << "op_add_eq"; return;
    case OO_MinusEqual:          Out << "op_sub_eq"; return;
    case OO_StarEqual:           Out << "op_mul_eq"; return;
    case OO_SlashEqual:          Out << "op_div_eq"; return;
    case OO_PercentEqual:        Out << "op_mod_eq"; return;
    case OO_AmpEqual:            Out << "op_and_eq"; return;
    case OO_PipeEqual:           Out << "op_or_eq"; return;
    case OO_CaretEqual:          Out << "op_xor_eq"; return;
    case OO_LessLessEqual:       Out << "op_shl_eq"; return;
    case OO_GreaterGreaterEqual: Out << "op_shr_eq"; return;
    case OO_Less:                Out << "op_lt"; return;
    case OO_Greater:             Out << "op_gt"; return;
    case OO_EqualEqual:          Out << "op_eq"; return;
    case OO_ExclaimEqual:        Out << "op_ne"; return;
    case OO_LessEqual:           Out << "op_le"; return;
    case OO_GreaterEqual:        Out << "op_ge"; return;
    case OO_Spaceship:           Out << "op_cmp"; return;
    case OO_LessLess:            Out << "op_shl"; return;
    case OO_GreaterGreater:      Out << "op_shr"; return;
    case OO_AmpAmp:              Out << "op_and"; return;
    case OO_PipePipe:            Out << "op_or"; return;
    case OO_PlusPlus:            Out << "op_inc"; return;
    case OO_MinusMinus:          Out << "op_dec"; return;
    case OO_Comma:               Out << "op_comma"; return;
    case OO_ArrowStar:           Out << "op_memptr"; return;
    case OO_Arrow:               Out << "op_arrow"; return;
    case OO_Call:                Out << "op_call"; return;
    case OO_Subscript:           Out << "op_index"; return;
    case OO_Coawait:             Out << "op_await"; return;
    case OO_Conditional:         Out << "op_cond"; return;
    case OO_None:
    case NUM_OVERLOADED_OPERATORS:
      llvm_unreachable("Invalid overloaded operator kind");
    }
    llvm_unreachable("Unhandled OverloadedOperatorKind");
  }

  static bool isUnaryOperatorDecl(const NamedDecl *ND) {
    const auto *FD = dyn_cast<FunctionDecl>(ND);
    if (!FD || FD->isVariadic())
      return false;
    if (const auto *MD = dyn_cast<CXXMethodDecl>(FD)) {
      if (MD->isImplicitObjectMemberFunction())
        return FD->getNumParams() == 0;
    }
    return FD->getNumParams() == 1;
  }

  void mangleUnqualifiedName(const NamedDecl *ND) {
    // Single unified constructor and single unified destructor (§1.2, §5.2).
    if (isa<CXXConstructorDecl>(ND)) {
      Out << "ctor";
      return;
    }

    if (isa<CXXDestructorDecl>(ND)) {
      Out << "dtor";
      return;
    }

    if (const auto *DD = dyn_cast<DecompositionDecl>(ND)) {
      Out << "decomp";
      for (const BindingDecl *BD : DD->bindings()) {
        Out << '$';
        mangleIdent(BD->getIdentifier());
      }
      Out << "$end";
      return;
    }

    DeclarationName Name = ND->getDeclName();
    switch (Name.getNameKind()) {
    case DeclarationName::Identifier:
      if (const IdentifierInfo *II = Name.getAsIdentifierInfo()) {
        mangleIdent(II);
      } else if (const auto *VD = dyn_cast<VarDecl>(ND)) {
        if (const auto *RD = VD->getType()->getAsRecordDecl()) {
          if (const FieldDecl *First = RD->findFirstNamedDataMember()) {
            Out << "anon_rec$";
            mangleIdent(First->getIdentifier());
            return;
          }
        }
        Out << "anon_var$" << Context.getAnonymousStructId(ND);
      } else {
        Out << "anon_decl$" << Context.getAnonymousStructId(ND);
      }
      return;

    case DeclarationName::CXXOperatorName:
      mangleOperatorName(Name.getCXXOverloadedOperator(),
                         isUnaryOperatorDecl(ND));
      return;

    case DeclarationName::CXXConversionFunctionName: {
      Out << "conv$";
      QualType ConvTy = Name.getCXXNameType();
      if (const auto *ConvD = dyn_cast<CXXConversionDecl>(ND))
        ConvTy = ConvD->getConversionType();
      mangleType(ConvTy);
      Out << "$end";
      return;
    }

    case DeclarationName::CXXLiteralOperatorName:
      Out << "lit$";
      mangleIdent(Name.getCXXLiteralIdentifier());
      return;

    case DeclarationName::CXXDeductionGuideName:
      Out << "guide";
      if (const TemplateDecl *TD = Name.getCXXDeductionGuideTemplate()) {
        if (const IdentifierInfo *II = TD->getIdentifier()) {
          Out << '$';
          mangleIdent(II);
        }
      }
      return;

    case DeclarationName::CXXConstructorName:
      Out << "ctor";
      return;

    case DeclarationName::CXXDestructorName:
      Out << "dtor";
      return;

    case DeclarationName::ObjCZeroArgSelector:
    case DeclarationName::ObjCOneArgSelector:
    case DeclarationName::ObjCMultiArgSelector:
      mangleIdent(Name.getAsString());
      return;

    case DeclarationName::CXXUsingDirective:
      Out << "using_dir";
      return;
    }
    llvm_unreachable("Unhandled DeclarationName::NameKind");
  }

  /// Mangles `<path>` [ `$tpl$<args>$end` ] [ `$d$<disc>` ].
  void mangleDeclPath(const NamedDecl *ND) {
    if (mangleScopePrefix(getEffectiveDeclContext(ND),
                          ND->getOwningModuleForLinkage()))
      Out << '$';
    mangleUnqualifiedName(ND);

    if (const auto *VTSD = dyn_cast<VarTemplateSpecializationDecl>(ND))
      mangleTemplateArgs(VTSD->getTemplateArgs().asArray());
    else if (const auto *CTSD = dyn_cast<ClassTemplateSpecializationDecl>(ND))
      mangleTemplateArgs(CTSD->getTemplateArgs().asArray());
    else if (const auto *FD = dyn_cast<FunctionDecl>(ND)) {
      if (const TemplateArgumentList *TAL = FD->getTemplateSpecializationArgs())
        mangleTemplateArgs(TAL->asArray());
    }

    unsigned Disc = 0;
    if (getEffectiveDeclContext(ND)->isFunctionOrMethod() &&
        Context.getNextDiscriminator(ND, Disc)) {
      Out << "$d$" << Disc;
    }
  }

  /// Mangles the qualifier and parameter list body inside `$sig$...$end` or
  /// `fn$<Ret>$args$...$end` (emits no leading `$`, ends with `$end`).
  void mangleSignatureBody(const FunctionProtoType *FPT,
                           bool IsExplicitObjectMethod = false) {
    Qualifiers MethodQuals = FPT->getMethodQuals();
    RefQualifierKind RQ = FPT->getRefQualifier();
    bool IsNoexcept = FPT->isNothrow(/*ResultIfDependent=*/false);

    bool First = true;
    auto EmitToken = [&](StringRef Tok) {
      if (!First)
        Out << '$';
      First = false;
      Out << Tok;
    };

    if (MethodQuals.hasConst())
      EmitToken("m_const");
    if (MethodQuals.hasVolatile())
      EmitToken("m_vol");
    if (MethodQuals.hasRestrict())
      EmitToken("m_restr");
    if (RQ == RQ_LValue)
      EmitToken("m_lref");
    else if (RQ == RQ_RValue)
      EmitToken("m_rref");
    if (IsNoexcept)
      EmitToken("m_noexc");
    if (IsExplicitObjectMethod)
      EmitToken("m_this");

    for (QualType ParamTy : FPT->param_types()) {
      if (!First)
        Out << '$';
      First = false;
      mangleType(ParamTy);
    }

    if (FPT->isVariadic())
      EmitToken("var");

    if (!First)
      Out << '$';
    Out << "end";
  }

  /// Mangles full entity encoding (without leading `N$`):
  /// `<path>` [ `$tpl$<args>$end` ] [ `$ret$<Ret>` ] [ `$sig$<sig>$end` ]
  void mangleEncoding(GlobalDecl GD) {
    const auto *ND = cast<NamedDecl>(GD.getDecl());
    mangleDeclPath(ND);

    // Unified destructor has no overloadable signature (§1.2: N$<Class>$dtor).
    if (isa<CXXDestructorDecl>(ND))
      return;

    if (const auto *FD = dyn_cast<FunctionDecl>(ND)) {
      const auto *FT = FD->getType()->getAs<FunctionType>();
      // Include return type for function template specializations (other than
      // ctors, dtors, and conversion operators) so return-type-differentiated
      // SFINAE overloads cannot collide.
      bool IsTemplateSpec = FD->getTemplateSpecializationArgs() != nullptr;
      bool IsSpecialReturn = isa<CXXConstructorDecl>(FD) ||
                             isa<CXXConversionDecl>(FD);
      if (IsTemplateSpec && !IsSpecialReturn && FT) {
        Out << "$ret$";
        mangleType(FT->getReturnType());
      }

      bool IsExplicitObj = false;
      if (const auto *MD = dyn_cast<CXXMethodDecl>(FD))
        IsExplicitObj = MD->isExplicitObjectMemberFunction();

      if (const auto *FPT = dyn_cast_or_null<FunctionProtoType>(FT)) {
        Out << "$sig$";
        mangleSignatureBody(FPT, IsExplicitObj);
      } else if (FT) {
        Out << "$sig$end";
      }
    }
  }

  //===--------------------------------------------------------------------===//
  // Template names & template arguments (docs/nocturne-cxx-abi.md §5.2)
  //===--------------------------------------------------------------------===//

  bool mangleNestedNameSpecifier(NestedNameSpecifier NNS) {
    if (!NNS)
      return false;
    switch (NNS.getKind()) {
    case NestedNameSpecifier::Kind::Null:
    case NestedNameSpecifier::Kind::Global:
      return false;
    case NestedNameSpecifier::Kind::Namespace: {
      auto [NS, Prefix] = NNS.getAsNamespaceAndPrefix();
      if (mangleNestedNameSpecifier(Prefix))
        Out << '$';
      const NamespaceDecl *CanonNS = NS->getNamespace();
      if (CanonNS->isAnonymousNamespace())
        Out << "anon";
      else
        mangleIdent(CanonNS->getIdentifier());
      return true;
    }
    case NestedNameSpecifier::Kind::Type:
      mangleType(QualType(NNS.getAsType(), 0));
      return true;
    case NestedNameSpecifier::Kind::MicrosoftSuper:
      if (const CXXRecordDecl *RD = NNS.getAsMicrosoftSuper()) {
        mangleTypePath(RD);
        return true;
      }
      return false;
    }
    return false;
  }

  void mangleTemplateName(TemplateName TN) {
    if (TN.isNull()) {
      Out << "null_tpl";
      return;
    }

    switch (TN.getKind()) {
    case TemplateName::Template:
    case TemplateName::UsingTemplate:
    case TemplateName::DeducedTemplate: {
      const TemplateDecl *TD = TN.getAsTemplateDecl();
      if (!TD) {
        Out << "null_tpl";
        return;
      }
      if (const auto *TTPD = dyn_cast<TemplateTemplateParmDecl>(TD)) {
        Out << "ttparm$" << TTPD->getDepth() << '$' << TTPD->getIndex();
        return;
      }
      if (mangleScopePrefix(getEffectiveDeclContext(TD),
                            TD->getOwningModuleForLinkage()))
        Out << '$';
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
      Out << "ttpack$" << Pack->getIndex();
      return;
    }
    case TemplateName::DependentTemplate: {
      const DependentTemplateName *DTN = TN.getAsDependentTemplateName();
      Out << "deptpl$";
      if (mangleNestedNameSpecifier(DTN->getQualifier()))
        Out << '$';
      IdentifierOrOverloadedOperator Name = DTN->getName();
      if (const IdentifierInfo *II = Name.getIdentifier())
        mangleIdent(II);
      else
        mangleOperatorName(Name.getOperator());
      Out << "$end";
      return;
    }
    case TemplateName::OverloadedTemplate: {
      const OverloadedTemplateStorage *OTS = TN.getAsOverloadedTemplate();
      if (OTS->size() > 0)
        mangleUnqualifiedName(*OTS->begin());
      else
        Out << "null_tpl";
      return;
    }
    case TemplateName::AssumedTemplate:
      Out << "assumed_tpl";
      return;
    }
  }

  void mangleAPValue(const APValue &Val, QualType Ty) {
    switch (Val.getKind()) {
    case APValue::None:
    case APValue::Indeterminate:
      Out << "undef";
      return;
    case APValue::Int:
      Out << "int$";
      mangleAPSInt(Val.getInt());
      return;
    case APValue::Float:
      Out << "flt$";
      mangleAPFloatHex(Val.getFloat());
      return;
    case APValue::FixedPoint:
      Out << "fix$";
      mangleAPSInt(Val.getFixedPoint().getValue());
      return;
    case APValue::ComplexInt:
      Out << "cint$";
      mangleAPSInt(Val.getComplexIntReal());
      Out << '$';
      mangleAPSInt(Val.getComplexIntImag());
      return;
    case APValue::ComplexFloat:
      Out << "cflt$";
      mangleAPFloatHex(Val.getComplexFloatReal());
      Out << '$';
      mangleAPFloatHex(Val.getComplexFloatImag());
      return;
    case APValue::LValue: {
      Out << "lval$";
      if (Val.isNullPointer()) {
        Out << "null";
        return;
      }
      APValue::LValueBase Base = Val.getLValueBase();
      if (const auto *VD = Base.dyn_cast<const ValueDecl *>()) {
        mangleDeclPath(VD);
      } else if (const auto *E = Base.dyn_cast<const Expr *>()) {
        mangleExpr(E);
      } else {
        Out << "null";
      }
      Out << "$off$";
      mangleSignedInt(Val.getLValueOffset().getQuantity());
      return;
    }
    case APValue::Vector: {
      unsigned N = Val.getVectorLength();
      QualType ElemTy =
          Ty->isVectorType() ? Ty->castAs<VectorType>()->getElementType() : Ty;
      Out << "vval$" << N;
      for (unsigned I = 0; I < N; ++I) {
        Out << '$';
        mangleAPValue(Val.getVectorElt(I), ElemTy);
      }
      Out << "$end";
      return;
    }
    case APValue::Matrix: {
      unsigned Rows = Val.getMatrixNumRows();
      unsigned Cols = Val.getMatrixNumColumns();
      unsigned Total = Val.getMatrixNumElements();
      QualType ElemTy = Ty->isMatrixType()
                            ? Ty->castAs<MatrixType>()->getElementType()
                            : Ty;
      Out << "mval$" << Rows << '$' << Cols;
      for (unsigned I = 0; I < Total; ++I) {
        Out << '$';
        mangleAPValue(Val.getMatrixElt(I), ElemTy);
      }
      Out << "$end";
      return;
    }
    case APValue::Array: {
      unsigned Size = Val.getArraySize();
      unsigned Init = Val.getArrayInitializedElts();
      QualType ElemTy =
          Ty->isArrayType() ? Ty->castAsArrayTypeUnsafe()->getElementType()
                            : Ty;
      Out << "aval$" << Size;
      for (unsigned I = 0; I < Init; ++I) {
        Out << '$';
        mangleAPValue(Val.getArrayInitializedElt(I), ElemTy);
      }
      if (Val.hasArrayFiller()) {
        Out << "$fill$";
        mangleAPValue(Val.getArrayFiller(), ElemTy);
      }
      Out << "$end";
      return;
    }
    case APValue::Struct: {
      Out << "recval";
      const CXXRecordDecl *RD = Ty->getAsCXXRecordDecl();
      unsigned NumBases = Val.getStructNumBases();
      if (RD) {
        unsigned BIdx = 0;
        for (const CXXBaseSpecifier &BS : RD->bases()) {
          if (BIdx < NumBases) {
            Out << '$';
            mangleAPValue(Val.getStructBase(BIdx), BS.getType());
          }
          ++BIdx;
        }
      } else {
        for (unsigned I = 0; I < NumBases; ++I) {
          Out << '$';
          mangleAPValue(Val.getStructBase(I), QualType());
        }
      }
      const RecordDecl *RecD = Ty->getAsRecordDecl();
      unsigned NumFields = Val.getStructNumFields();
      if (RecD) {
        unsigned FIdx = 0;
        for (const FieldDecl *FD : RecD->fields()) {
          if (FIdx < NumFields) {
            Out << '$';
            mangleAPValue(Val.getStructField(FIdx), FD->getType());
          }
          ++FIdx;
        }
      } else {
        for (unsigned I = 0; I < NumFields; ++I) {
          Out << '$';
          mangleAPValue(Val.getStructField(I), QualType());
        }
      }
      Out << "$end";
      return;
    }
    case APValue::Union: {
      Out << "uval$";
      if (const FieldDecl *FD = Val.getUnionField()) {
        if (const IdentifierInfo *II = FD->getIdentifier())
          mangleIdent(II);
        else
          Out << FD->getFieldIndex();
        Out << '$';
        mangleAPValue(Val.getUnionValue(), FD->getType());
      } else {
        Out << "none";
      }
      Out << "$end";
      return;
    }
    case APValue::MemberPointer: {
      Out << "mpval$";
      if (const ValueDecl *D = Val.getMemberPointerDecl())
        mangleDeclPath(D);
      else
        Out << "null";
      return;
    }
    case APValue::AddrLabelDiff:
      Out << "ldiff";
      return;
    }
  }

  void mangleTemplateArg(const TemplateArgument &Arg) {
    switch (Arg.getKind()) {
    case TemplateArgument::Null:
      Out << "null_arg";
      return;
    case TemplateArgument::Type:
      mangleType(Arg.getAsType());
      return;
    case TemplateArgument::Integral:
      // val$<T>$<num> (§5.2)
      Out << "val$";
      mangleType(Arg.getIntegralType());
      Out << '$';
      mangleAPSInt(Arg.getAsIntegral());
      return;
    case TemplateArgument::NullPtr:
      Out << "nullval$";
      mangleType(Arg.getNullPtrType());
      return;
    case TemplateArgument::Declaration: {
      Out << "decl$";
      const ValueDecl *D = Arg.getAsDecl();
      if (const auto *FD = dyn_cast<FunctionDecl>(D))
        mangleEncoding(GlobalDecl(FD));
      else
        mangleDeclPath(D);
      Out << "$end";
      return;
    }
    case TemplateArgument::StructuralValue:
      Out << "sval$";
      mangleType(Arg.getStructuralValueType());
      Out << '$';
      mangleAPValue(Arg.getAsStructuralValue(), Arg.getStructuralValueType());
      Out << "$end";
      return;
    case TemplateArgument::Template:
      Out << "tref$";
      mangleTemplateName(Arg.getAsTemplate());
      Out << "$end";
      return;
    case TemplateArgument::TemplateExpansion:
      Out << "texp$";
      mangleTemplateName(Arg.getAsTemplateOrTemplatePattern());
      Out << "$end";
      return;
    case TemplateArgument::Expression:
      Out << "expr$";
      mangleExpr(Arg.getAsExpr());
      Out << "$end";
      return;
    case TemplateArgument::Pack:
      // pack$<args>$end (§5.2)
      Out << "pack";
      for (const TemplateArgument &Elem : Arg.pack_elements()) {
        Out << '$';
        mangleTemplateArg(Elem);
      }
      Out << "$end";
      return;
    }
  }

  void mangleTemplateArgs(ArrayRef<TemplateArgument> Args) {
    // $tpl$<arg1>$<arg2>...$end (§5.1)
    Out << "$tpl";
    for (const TemplateArgument &Arg : Args) {
      Out << '$';
      mangleTemplateArg(Arg);
    }
    Out << "$end";
  }

  //===--------------------------------------------------------------------===//
  // Dependent expression mangling (word-tagged, `$`-delimited)
  //===--------------------------------------------------------------------===//

  void mangleExpr(const Expr *E) {
    if (!E) {
      Out << "e_null";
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
      Out << "lit_i$";
      mangleType(IL->getType());
      Out << '$';
      mangleAPIntUnsigned(IL->getValue());
      return;
    }
    if (const auto *BL = dyn_cast<CXXBoolLiteralExpr>(E)) {
      Out << (BL->getValue() ? "lit_true" : "lit_false");
      return;
    }
    if (const auto *CL = dyn_cast<CharacterLiteral>(E)) {
      Out << "lit_c$";
      mangleType(CL->getType());
      Out << '$' << CL->getValue();
      return;
    }
    if (const auto *FL = dyn_cast<FloatingLiteral>(E)) {
      Out << "lit_f$";
      mangleType(FL->getType());
      Out << '$';
      mangleAPFloatHex(FL->getValue());
      return;
    }
    if (isa<CXXNullPtrLiteralExpr>(E)) {
      Out << "lit_null";
      return;
    }
    if (const auto *DRE = dyn_cast<DeclRefExpr>(E)) {
      const ValueDecl *D = DRE->getDecl();
      if (const auto *NTTP = dyn_cast<NonTypeTemplateParmDecl>(D)) {
        Out << "nttp$" << NTTP->getDepth() << '$' << NTTP->getIndex();
        return;
      }
      Out << "ref_d$";
      mangleDeclPath(D);
      Out << "$end";
      return;
    }
    if (const auto *UO = dyn_cast<UnaryOperator>(E)) {
      Out << "uop$" << static_cast<unsigned>(UO->getOpcode()) << '$';
      mangleExpr(UO->getSubExpr());
      return;
    }
    if (const auto *BO = dyn_cast<BinaryOperator>(E)) {
      Out << "bop$" << static_cast<unsigned>(BO->getOpcode()) << '$';
      mangleExpr(BO->getLHS());
      Out << '$';
      mangleExpr(BO->getRHS());
      return;
    }
    if (const auto *CO = dyn_cast<ConditionalOperator>(E)) {
      Out << "cond$";
      mangleExpr(CO->getCond());
      Out << '$';
      mangleExpr(CO->getTrueExpr());
      Out << '$';
      mangleExpr(CO->getFalseExpr());
      return;
    }
    if (const auto *CE = dyn_cast<CallExpr>(E)) {
      Out << "call$";
      mangleExpr(CE->getCallee());
      for (const Expr *Arg : CE->arguments()) {
        Out << '$';
        mangleExpr(Arg);
      }
      Out << "$end";
      return;
    }
    if (const auto *EC = dyn_cast<ExplicitCastExpr>(E)) {
      Out << "cast$";
      mangleType(EC->getTypeAsWritten());
      Out << '$';
      mangleExpr(EC->getSubExpr());
      return;
    }
    if (const auto *UETT = dyn_cast<UnaryExprOrTypeTraitExpr>(E)) {
      Out << "trait$" << static_cast<unsigned>(UETT->getKind()) << '$';
      if (UETT->isArgumentType()) {
        Out << "ty$";
        mangleType(UETT->getArgumentType());
      } else {
        Out << "ex$";
        mangleExpr(UETT->getArgumentExpr());
      }
      return;
    }
    if (const auto *SOPE = dyn_cast<SizeOfPackExpr>(E)) {
      Out << "packlen$";
      if (const NamedDecl *Pack = SOPE->getPack()) {
        if (const auto *TTP = dyn_cast<TemplateTypeParmDecl>(Pack))
          Out << TTP->getDepth() << '$' << TTP->getIndex();
        else if (const auto *NTTP = dyn_cast<NonTypeTemplateParmDecl>(Pack))
          Out << NTTP->getDepth() << '$' << NTTP->getIndex();
        else if (const auto *TTTP = dyn_cast<TemplateTemplateParmDecl>(Pack))
          Out << TTTP->getDepth() << '$' << TTTP->getIndex();
        else if (const IdentifierInfo *II = Pack->getIdentifier())
          mangleIdent(II);
        else
          Out << '0';
      } else {
        Out << '0';
      }
      return;
    }
    if (const auto *ME = dyn_cast<MemberExpr>(E)) {
      Out << "mem$";
      mangleExpr(ME->getBase());
      Out << '$';
      mangleUnqualifiedName(ME->getMemberDecl());
      return;
    }
    if (const auto *DSME = dyn_cast<CXXDependentScopeMemberExpr>(E)) {
      Out << "dmem$";
      if (!DSME->isImplicitAccess())
        mangleExpr(DSME->getBase());
      else
        Out << "e_null";
      Out << '$';
      DeclarationName DN = DSME->getMemberNameInfo().getName();
      if (const IdentifierInfo *II = DN.getAsIdentifierInfo())
        mangleIdent(II);
      else if (DN.getNameKind() == DeclarationName::CXXOperatorName)
        mangleOperatorName(DN.getCXXOverloadedOperator());
      else
        Out << '0';
      return;
    }
    if (const auto *DSDRE = dyn_cast<DependentScopeDeclRefExpr>(E)) {
      Out << "dref$";
      if (mangleNestedNameSpecifier(DSDRE->getQualifier()))
        Out << '$';
      DeclarationName DN = DSDRE->getDeclName();
      if (const IdentifierInfo *II = DN.getAsIdentifierInfo())
        mangleIdent(II);
      else if (DN.getNameKind() == DeclarationName::CXXOperatorName)
        mangleOperatorName(DN.getCXXOverloadedOperator());
      else
        Out << '0';
      Out << "$end";
      return;
    }
    if (const auto *ULE = dyn_cast<UnresolvedLookupExpr>(E)) {
      Out << "ulookup$";
      DeclarationName DN = ULE->getName();
      if (const IdentifierInfo *II = DN.getAsIdentifierInfo())
        mangleIdent(II);
      else if (DN.getNameKind() == DeclarationName::CXXOperatorName)
        mangleOperatorName(DN.getCXXOverloadedOperator());
      else
        Out << '0';
      return;
    }
    if (const auto *PEE = dyn_cast<PackExpansionExpr>(E)) {
      Out << "pexp$";
      mangleExpr(PEE->getPattern());
      return;
    }
    if (const auto *FE = dyn_cast<CXXFoldExpr>(E)) {
      Out << "fold$" << static_cast<unsigned>(FE->getOperator()) << '$';
      if (FE->getLHS())
        mangleExpr(FE->getLHS());
      else
        Out << "e_null";
      Out << '$';
      if (FE->getRHS())
        mangleExpr(FE->getRHS());
      else
        Out << "e_null";
      Out << "$end";
      return;
    }
    if (const auto *TE = dyn_cast<CXXTypeidExpr>(E)) {
      Out << "typeid$";
      if (TE->isTypeOperand()) {
        Out << "ty$";
        mangleType(TE->getTypeOperand(getASTContext()));
      } else {
        Out << "ex$";
        mangleExpr(TE->getExprOperand());
      }
      return;
    }
    if (const auto *ILE = dyn_cast<InitListExpr>(E)) {
      Out << "initlist";
      for (const Expr *Init : ILE->inits()) {
        Out << '$';
        mangleExpr(Init);
      }
      Out << "$end";
      return;
    }
    if (const auto *CCE = dyn_cast<CXXConstructExpr>(E)) {
      Out << "ctor_ex$";
      mangleType(CCE->getType());
      for (const Expr *Arg : CCE->arguments()) {
        Out << '$';
        mangleExpr(Arg);
      }
      Out << "$end";
      return;
    }
    if (const auto *UCE = dyn_cast<CXXUnresolvedConstructExpr>(E)) {
      Out << "ctor_ex$";
      mangleType(UCE->getTypeAsWritten());
      for (const Expr *Arg : UCE->arguments()) {
        Out << '$';
        mangleExpr(Arg);
      }
      Out << "$end";
      return;
    }

    // Generic fallback for any other expression node.
    Out << "expr_k$" << static_cast<unsigned>(E->getStmtClass()) << '$';
    if (!E->getType().isNull())
      mangleType(E->getType());
    else
      Out << "void";
  }

  //===--------------------------------------------------------------------===//
  // Type mangling (docs/nocturne-cxx-abi.md §5.2)
  //===--------------------------------------------------------------------===//

  void mangleQualifiers(Qualifiers Quals) {
    if (Quals.hasConst())
      Out << "const$";
    if (Quals.hasVolatile())
      Out << "vol$";
    if (Quals.hasRestrict())
      Out << "restr$";
    LangAS AS = Quals.getAddressSpace();
    if (AS != LangAS::Default) {
      if (isTargetAddressSpace(AS))
        Out << "as$" << toTargetAddressSpace(AS) << '$';
      else
        Out << "las$" << static_cast<unsigned>(AS) << '$';
    }
  }

  void mangleBuiltinType(const BuiltinType *T) {
    if (NormalizeIntegers && T->isInteger() &&
        T->getKind() != BuiltinType::Bool) {
      uint64_t Bits = getASTContext().getTypeSize(T);
      Out << (T->isSignedInteger() ? 'i' : 'u') << Bits;
      return;
    }

    switch (T->getKind()) {
    case BuiltinType::Void:      Out << "void";   return;
    case BuiltinType::Bool:      Out << "bool";   return;
    case BuiltinType::Char_S:
    case BuiltinType::Char_U:    Out << "char";   return;
    case BuiltinType::SChar:     Out << "s8";     return;
    case BuiltinType::UChar:     Out << "u8";     return;
    case BuiltinType::Short:     Out << "i16";    return;
    case BuiltinType::UShort:    Out << "u16";    return;
    case BuiltinType::Int:
      Out << (getASTContext().getTargetInfo().getIntWidth() == 32 ? "i32"
                                                                  : "i64");
      return;
    case BuiltinType::UInt:
      Out << (getASTContext().getTargetInfo().getIntWidth() == 32 ? "u32"
                                                                  : "u64");
      return;
    case BuiltinType::Long:      Out << "long";   return;
    case BuiltinType::ULong:     Out << "ulong";  return;
    case BuiltinType::LongLong:  Out << "llong";  return;
    case BuiltinType::ULongLong: Out << "ullong"; return;
    case BuiltinType::Int128:    Out << "i128";   return;
    case BuiltinType::UInt128:   Out << "u128";   return;
    case BuiltinType::WChar_S:
    case BuiltinType::WChar_U:   Out << "wchar";  return;
    case BuiltinType::Char8:     Out << "c8";     return;
    case BuiltinType::Char16:    Out << "c16";    return;
    case BuiltinType::Char32:    Out << "c32";    return;
    case BuiltinType::Float16:   Out << "f16";    return;
    case BuiltinType::Half:      Out << "half";   return;
    case BuiltinType::BFloat16:  Out << "bf16";   return;
    case BuiltinType::Float:     Out << "f32";    return;
    case BuiltinType::Double:    Out << "f64";    return;
    case BuiltinType::LongDouble: Out << "ldbl";  return;
    case BuiltinType::Float128:  Out << "f128";   return;
    case BuiltinType::Ibm128:    Out << "ibm128"; return;
    case BuiltinType::NullPtr:   Out << "null_t"; return;
    case BuiltinType::Dependent: Out << "dep_t";  return;
    default:
      Out << "builtin$" << static_cast<unsigned>(T->getKind());
      return;
    }
  }

  void mangleType(QualType T) {
    if (T.isNull()) {
      Out << "void";
      return;
    }

    QualType Canon = getASTContext().getCanonicalType(T);
    SplitQualType Split = Canon.split();
    mangleQualifiers(Split.Quals);

    const Type *Ty = Split.Ty;
    switch (Ty->getTypeClass()) {
    case Type::Builtin:
      mangleBuiltinType(cast<BuiltinType>(Ty));
      return;

    case Type::Pointer:
      Out << "ptr$";
      mangleType(cast<PointerType>(Ty)->getPointeeType());
      return;

    case Type::LValueReference:
      Out << "ref$";
      mangleType(cast<LValueReferenceType>(Ty)->getPointeeType());
      return;

    case Type::RValueReference:
      Out << "rref$";
      mangleType(cast<RValueReferenceType>(Ty)->getPointeeType());
      return;

    case Type::MemberPointer: {
      const auto *MPT = cast<MemberPointerType>(Ty);
      Out << "mptr$";
      NestedNameSpecifier Qual = MPT->getQualifier();
      if (Qual && Qual.getKind() == NestedNameSpecifier::Kind::Type) {
        mangleType(QualType(Qual.getAsType(), 0));
      } else if (const CXXRecordDecl *RD = MPT->getMostRecentCXXRecordDecl()) {
        Out << "type$";
        mangleTypePath(RD);
        Out << "$end";
      } else {
        Out << "void";
      }
      Out << '$';
      mangleType(MPT->getPointeeType());
      return;
    }

    case Type::ConstantArray:
    case Type::ArrayParameter: {
      const auto *CAT = cast<ConstantArrayType>(Ty);
      Out << "arr$";
      mangleAPIntUnsigned(CAT->getSize());
      Out << '$';
      mangleType(CAT->getElementType());
      return;
    }

    case Type::IncompleteArray:
      Out << "arr$u$";
      mangleType(cast<IncompleteArrayType>(Ty)->getElementType());
      return;

    case Type::VariableArray:
      Out << "arr$v$";
      mangleType(cast<VariableArrayType>(Ty)->getElementType());
      return;

    case Type::DependentSizedArray: {
      const auto *DSAT = cast<DependentSizedArrayType>(Ty);
      Out << "arr$d$";
      mangleExpr(DSAT->getSizeExpr());
      Out << '$';
      mangleType(DSAT->getElementType());
      return;
    }

    case Type::FunctionProto: {
      // fn$<Ret>$args$<P...>$end (§5.2)
      const auto *FPT = cast<FunctionProtoType>(Ty);
      Out << "fn$";
      mangleType(FPT->getReturnType());
      Out << "$args$";
      mangleSignatureBody(FPT);
      return;
    }

    case Type::FunctionNoProto: {
      const auto *FNPT = cast<FunctionNoProtoType>(Ty);
      Out << "fn$";
      mangleType(FNPT->getReturnType());
      Out << "$args$end";
      return;
    }

    case Type::Record:
    case Type::Enum: {
      // type$<path>$end (§5.2)
      const auto *TT = cast<TagType>(Ty);
      Out << "type$";
      mangleTypePath(TT->getDecl());
      Out << "$end";
      return;
    }

    case Type::InjectedClassName: {
      const auto *ICNT = cast<InjectedClassNameType>(Ty);
      Out << "type$";
      mangleTypePath(ICNT->getDecl());
      ArrayRef<TemplateArgument> Args = ICNT->getTemplateArgs(getASTContext());
      if (!Args.empty())
        mangleTemplateArgs(Args);
      Out << "$end";
      return;
    }

    case Type::TemplateSpecialization: {
      const auto *TST = cast<TemplateSpecializationType>(Ty);
      Out << "tpltype$";
      mangleTemplateName(TST->getTemplateName());
      mangleTemplateArgs(TST->template_arguments());
      Out << "$end";
      return;
    }

    case Type::DependentName: {
      const auto *DNT = cast<DependentNameType>(Ty);
      Out << "depname$";
      if (mangleNestedNameSpecifier(DNT->getQualifier()))
        Out << '$';
      mangleIdent(DNT->getIdentifier());
      Out << "$end";
      return;
    }

    case Type::TemplateTypeParm: {
      const auto *TTPT = cast<TemplateTypeParmType>(Ty);
      Out << "tparm$" << TTPT->getDepth() << '$' << TTPT->getIndex();
      return;
    }

    case Type::Auto: {
      const auto *AT = cast<AutoType>(Ty);
      if (AT->isDeduced() && !AT->getDeducedType().isNull()) {
        mangleType(AT->getDeducedType());
        return;
      }
      Out << (AT->isDecltypeAuto() ? "dauto_t" : "auto_t");
      if (AT->isConstrained()) {
        Out << "$by$";
        if (const TemplateDecl *CD = AT->getTypeConstraintConcept())
          mangleDeclPath(CD);
        if (!AT->getTypeConstraintArguments().empty())
          mangleTemplateArgs(AT->getTypeConstraintArguments());
        Out << "$end";
      }
      return;
    }

    case Type::DeducedTemplateSpecialization: {
      const auto *DTST = cast<DeducedTemplateSpecializationType>(Ty);
      if (DTST->isDeduced() && !DTST->getDeducedType().isNull()) {
        mangleType(DTST->getDeducedType());
        return;
      }
      Out << "dtpl$";
      mangleTemplateName(DTST->getTemplateName());
      Out << "$end";
      return;
    }

    case Type::Decltype: {
      const auto *DT = cast<DecltypeType>(Ty);
      if (!DT->isDependentType() && !DT->getUnderlyingType().isNull()) {
        mangleType(DT->getUnderlyingType());
        return;
      }
      Out << "decltype$";
      mangleExpr(DT->getUnderlyingExpr());
      Out << "$end";
      return;
    }

    case Type::TypeOfExpr: {
      const auto *TOE = cast<TypeOfExprType>(Ty);
      Out << "decltype$";
      mangleExpr(TOE->getUnderlyingExpr());
      Out << "$end";
      return;
    }

    case Type::TypeOf:
      mangleType(cast<TypeOfType>(Ty)->getUnmodifiedType());
      return;

    case Type::PackExpansion:
      Out << "packexp$";
      mangleType(cast<PackExpansionType>(Ty)->getPattern());
      return;

    case Type::PackIndexing: {
      const auto *PIT = cast<PackIndexingType>(Ty);
      if (PIT->hasSelectedType()) {
        mangleType(PIT->getSelectedType());
        return;
      }
      Out << "packidx$";
      mangleType(PIT->getPattern());
      Out << '$';
      mangleExpr(PIT->getIndexExpr());
      Out << "$end";
      return;
    }

    case Type::SubstTemplateTypeParmPack: {
      const auto *SP = cast<SubstTemplateTypeParmPackType>(Ty);
      Out << "tpack$" << SP->getIndex();
      return;
    }

    case Type::SubstBuiltinTemplatePack: {
      const auto *SP = cast<SubstBuiltinTemplatePackType>(Ty);
      Out << "btpack$";
      mangleTemplateArg(SP->getArgumentPack());
      Out << "$end";
      return;
    }

    case Type::Vector:
    case Type::ExtVector: {
      const auto *VT = cast<VectorType>(Ty);
      Out << "vec$" << VT->getNumElements() << '$';
      mangleType(VT->getElementType());
      return;
    }

    case Type::DependentVector: {
      const auto *DVT = cast<DependentVectorType>(Ty);
      Out << "dvec$";
      mangleExpr(DVT->getSizeExpr());
      Out << '$';
      mangleType(DVT->getElementType());
      Out << "$end";
      return;
    }

    case Type::DependentSizedExtVector: {
      const auto *DSEVT = cast<DependentSizedExtVectorType>(Ty);
      Out << "devec$";
      mangleExpr(DSEVT->getSizeExpr());
      Out << '$';
      mangleType(DSEVT->getElementType());
      Out << "$end";
      return;
    }

    case Type::BitInt: {
      const auto *BIT = cast<BitIntType>(Ty);
      if (NormalizeIntegers) {
        Out << (BIT->isUnsigned() ? 'u' : 'i') << BIT->getNumBits();
      } else {
        Out << (BIT->isUnsigned() ? "bu$" : "bi$") << BIT->getNumBits();
      }
      return;
    }

    case Type::DependentBitInt: {
      const auto *DBIT = cast<DependentBitIntType>(Ty);
      Out << (DBIT->isUnsigned() ? "dbu$" : "dbi$");
      mangleExpr(DBIT->getNumBitsExpr());
      Out << "$end";
      return;
    }

    case Type::Complex:
      Out << "cplx$";
      mangleType(cast<ComplexType>(Ty)->getElementType());
      return;

    case Type::Atomic:
      Out << "atom$";
      mangleType(cast<AtomicType>(Ty)->getValueType());
      return;

    case Type::BlockPointer:
      Out << "blk$";
      mangleType(cast<BlockPointerType>(Ty)->getPointeeType());
      return;

    case Type::ConstantMatrix: {
      const auto *CMT = cast<ConstantMatrixType>(Ty);
      Out << "mat$" << CMT->getNumRows() << '$' << CMT->getNumColumns() << '$';
      mangleType(CMT->getElementType());
      return;
    }

    case Type::DependentSizedMatrix: {
      const auto *DSMT = cast<DependentSizedMatrixType>(Ty);
      Out << "dmat$";
      mangleExpr(DSMT->getRowExpr());
      Out << '$';
      mangleExpr(DSMT->getColumnExpr());
      Out << '$';
      mangleType(DSMT->getElementType());
      Out << "$end";
      return;
    }

    case Type::DependentAddressSpace: {
      const auto *DAST = cast<DependentAddressSpaceType>(Ty);
      Out << "das$";
      mangleExpr(DAST->getAddrSpaceExpr());
      Out << '$';
      mangleType(DAST->getPointeeType());
      Out << "$end";
      return;
    }

    case Type::UnaryTransform: {
      const auto *UTT = cast<UnaryTransformType>(Ty);
      Out << "utx$" << static_cast<unsigned>(UTT->getUTTKind()) << '$';
      mangleType(UTT->getBaseType());
      return;
    }

    case Type::UnresolvedUsing: {
      const auto *UUT = cast<UnresolvedUsingType>(Ty);
      Out << "using$";
      mangleDeclPath(UUT->getDecl());
      Out << "$end";
      return;
    }

    case Type::Pipe: {
      const auto *PT = cast<PipeType>(Ty);
      Out << (PT->isReadOnly() ? "pipe_r$" : "pipe_w$");
      mangleType(PT->getElementType());
      return;
    }

    case Type::OverflowBehavior: {
      const auto *OBT = cast<OverflowBehaviorType>(Ty);
      Out << (OBT->isWrapKind() ? "ovf_w$" : "ovf_t$");
      mangleType(OBT->getUnderlyingType());
      return;
    }

    case Type::ObjCInterface:
      Out << "objc$";
      mangleIdent(cast<ObjCInterfaceType>(Ty)->getDecl()->getName());
      return;

    case Type::ObjCObject:
      Out << "objc_obj$";
      mangleType(cast<ObjCObjectType>(Ty)->getBaseType());
      return;

    case Type::ObjCObjectPointer:
      Out << "ptr$";
      mangleType(cast<ObjCObjectPointerType>(Ty)->getPointeeType());
      return;

    case Type::HLSLAttributedResource:
    case Type::HLSLInlineSpirv:
      Out << "hlsl$" << static_cast<unsigned>(Ty->getTypeClass());
      return;

    // NeverCanonical sugar types are already stripped by getCanonicalType().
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
  // Thunk adjustment helpers (uses Thunk.h Nocturne fields exclusively)
  //===--------------------------------------------------------------------===//

  void mangleThisAdjustment(const ThisAdjustment &Adj) {
    Out << "nv$";
    mangleSignedInt(Adj.NonVirtual);
    uint64_t VCallIdx1 = Adj.Virtual.Nocturne.VCallIndex;
    if (VCallIdx1 != 0)
      Out << "$vc$" << (VCallIdx1 - 1);
  }

  void mangleReturnAdjustment(const ReturnAdjustment &Adj) {
    Out << "nv$";
    mangleSignedInt(Adj.NonVirtual);
    uint64_t VBaseIdx1 = Adj.Virtual.Nocturne.VBaseIndex;
    if (VBaseIdx1 != 0)
      Out << "$vb$" << (VBaseIdx1 - 1);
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
  Out << "N$";
  Mangler.mangleEncoding(GD);
}

void NocturneMangleContextImpl::mangleThunk(const CXXMethodDecl *MD,
                                            const ThunkInfo &Thunk,
                                            bool ElideOverrideInfo,
                                            raw_ostream &Out) {
  // N$thunk$<this-adj>[$ret$<ret-adj>]$to$<target> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N$thunk$";
  Mangler.mangleThisAdjustment(Thunk.This);
  if (!Thunk.Return.isEmpty()) {
    Out << "$ret$";
    Mangler.mangleReturnAdjustment(Thunk.Return);
  }
  Out << "$to$";
  Mangler.mangleEncoding(GlobalDecl(MD));
}

void NocturneMangleContextImpl::mangleCXXDtorThunk(const CXXDestructorDecl *DD,
                                                   CXXDtorType Type,
                                                   const ThunkInfo &Thunk,
                                                   bool ElideOverrideInfo,
                                                   raw_ostream &Out) {
  // N$thunk$<this-adj>[$ret$<ret-adj>]$to$<target> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N$thunk$";
  Mangler.mangleThisAdjustment(Thunk.This);
  if (!Thunk.Return.isEmpty()) {
    Out << "$ret$";
    Mangler.mangleReturnAdjustment(Thunk.Return);
  }
  Out << "$to$";
  Mangler.mangleEncoding(GlobalDecl(DD, Dtor_Unified));
}

void NocturneMangleContextImpl::mangleReferenceTemporary(
    const VarDecl *D, unsigned ManglingNumber, raw_ostream &Out) {
  // N$tmp$<index>$<path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N$tmp$" << ManglingNumber << '$';
  Mangler.mangleDeclPath(D);
}

void NocturneMangleContextImpl::mangleCXXVTable(const CXXRecordDecl *RD,
                                                raw_ostream &Out) {
  // N$vt$<type-path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N$vt$";
  Mangler.mangleTypePath(RD);
}

void NocturneMangleContextImpl::mangleCXXCtorVTable(const CXXRecordDecl *RD,
                                                    int64_t Offset,
                                                    const CXXRecordDecl *Type,
                                                    raw_ostream &Out) {
  // N$vc$<derived-path>$at$<offset>$for$<base-path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N$vc$";
  Mangler.mangleTypePath(RD);
  Out << "$at$";
  Mangler.mangleSignedInt(Offset);
  Out << "$for$";
  Mangler.mangleTypePath(Type);
}

void NocturneMangleContextImpl::mangleCXXVTT(const CXXRecordDecl *RD,
                                             raw_ostream &Out) {
  mangleCXXSubVTableArray(RD, Out);
}

void NocturneMangleContextImpl::mangleCXXVBaseTable(const CXXRecordDecl *RD,
                                                    uint64_t SubIndex,
                                                    raw_ostream &Out) {
  // N$vb$<type-path>[$sub$<sub-index>] (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N$vb$";
  Mangler.mangleTypePath(RD);
  if (SubIndex != 0)
    Out << "$sub$" << SubIndex;
}

void NocturneMangleContextImpl::mangleCXXVCallTable(const CXXRecordDecl *RD,
                                                    uint64_t SubIndex,
                                                    raw_ostream &Out) {
  // N$vcall$<type-path>[$sub$<sub-index>] (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N$vcall$";
  Mangler.mangleTypePath(RD);
  if (SubIndex != 0)
    Out << "$sub$" << SubIndex;
}

void NocturneMangleContextImpl::mangleCXXSubVTableArray(const CXXRecordDecl *RD,
                                                        raw_ostream &Out) {
  // N$subvt$<type-path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N$subvt$";
  Mangler.mangleTypePath(RD);
}

void NocturneMangleContextImpl::mangleCXXRTTI(QualType T, raw_ostream &Out) {
  // N$ti$<type> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N$ti$";
  Mangler.mangleType(T);
}

void NocturneMangleContextImpl::mangleCXXRTTIBaseArray(const CXXRecordDecl *RD,
                                                       raw_ostream &Out) {
  // N$tb$<type-path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N$tb$";
  Mangler.mangleTypePath(RD);
}

void NocturneMangleContextImpl::mangleCXXRTTIName(QualType T, raw_ostream &Out,
                                                  bool NormalizeIntegers) {
  // N$ts$<type> (§5.1)
  NocturneNameMangler Mangler(*this, Out, NormalizeIntegers);
  Out << "N$ts$";
  Mangler.mangleType(T);
}

void NocturneMangleContextImpl::mangleCanonicalTypeName(
    QualType T, raw_ostream &Out, bool NormalizeIntegers) {
  // Raw canonical <type> string without N$ts$ prefix.
  NocturneNameMangler Mangler(*this, Out, NormalizeIntegers);
  Mangler.mangleType(T);
}

void NocturneMangleContextImpl::mangleStringLiteral(const StringLiteral *,
                                                    raw_ostream &) {
  llvm_unreachable("Nocturne ABI does not mangle string literals");
}

void NocturneMangleContextImpl::mangleStaticGuardVariable(const VarDecl *D,
                                                          raw_ostream &Out) {
  // N$gate$<path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N$gate$";
  Mangler.mangleDeclPath(D);
}

void NocturneMangleContextImpl::mangleDynamicInitializer(const VarDecl *D,
                                                         raw_ostream &Out) {
  // N$init$<path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N$init$";
  Mangler.mangleDeclPath(D);
}

void NocturneMangleContextImpl::mangleDynamicAtExitDestructor(
    const VarDecl *D, raw_ostream &Out) {
  // N$fini$<path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N$fini$";
  Mangler.mangleDeclPath(D);
}

void NocturneMangleContextImpl::mangleSEHFilterExpression(
    GlobalDecl EnclosingDecl, raw_ostream &Out) {
  NocturneNameMangler Mangler(*this, Out);
  Out << "N$seh_filter$";
  Mangler.mangleEncoding(EnclosingDecl);
}

void NocturneMangleContextImpl::mangleSEHFinallyBlock(GlobalDecl EnclosingDecl,
                                                     raw_ostream &Out) {
  NocturneNameMangler Mangler(*this, Out);
  Out << "N$seh_finally$";
  Mangler.mangleEncoding(EnclosingDecl);
}

void NocturneMangleContextImpl::mangleThreadLocalInit(const VarDecl *D,
                                                      raw_ostream &Out) {
  // N$tls_init$<path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N$tls_init$";
  Mangler.mangleDeclPath(D);
}

void NocturneMangleContextImpl::mangleThreadLocalWrapper(const VarDecl *D,
                                                         raw_ostream &Out) {
  // N$tls_get$<path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N$tls_get$";
  Mangler.mangleDeclPath(D);
}

void NocturneMangleContextImpl::mangleLambdaSig(const CXXRecordDecl *Lambda,
                                                raw_ostream &Out) {
  NocturneNameMangler Mangler(*this, Out);
  Mangler.mangleLambdaSignature(Lambda);
}

void NocturneMangleContextImpl::mangleModuleInitializer(const Module *M,
                                                        raw_ostream &Out) {
  // N$mod$<module-name> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N$mod$";
  Mangler.mangleModuleName(M);
}

NocturneMangleContext *
NocturneMangleContext::create(ASTContext &Context, DiagnosticsEngine &Diags,
                              bool IsAux) {
  return new NocturneMangleContextImpl(Context, Diags, IsAux);
}
