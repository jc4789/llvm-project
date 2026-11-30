//===--- NocturneMangle.cpp - Nocturne OS Native C++ Name Mangler ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Implements the 100% native Nocturne C++ ABI strict LL(1) `N!` name mangling
// grammar and 0-based back-reference table (`#<k>`) specified in
// docs/nocturne-cxx-abi.md §5.1–§5.3.
//
// Every user identifier is length-prefixed (`<byte_len>:<exact_utf8_bytes>`),
// guaranteeing zero collisions with ABI tokens (`@`, `#`, `.`, `<`, `(`, `*`,
// `&`, `[`, and lowercase primitive type names). Constructors and destructors
// have single unified entries (`@ctor`, `@dtor` with no signature).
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
#include <optional>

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

static const Decl *canonicalizeDeclKey(const Decl *D) {
  if (!D)
    return nullptr;
  if (const auto *USD = dyn_cast<UsingShadowDecl>(D))
    D = USD->getUnderlyingDecl();
  return D->getCanonicalDecl();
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

/// Core recursive Nocturne LL(1) `N!` name mangler with 0-based `#<k>`
/// back-reference compression synchronized 1:1 with NocturneDemangle.cpp
/// (docs/nocturne-cxx-abi.md §5.1–§5.3).
class NocturneNameMangler {
  NocturneMangleContextImpl &Context;
  raw_ostream &Out;
  bool NormalizeIntegers = false;

  /// Per-symbol 0-based back-reference table (T = []).
  unsigned NextSubstId = 0;
  llvm::DenseMap<const Decl *, unsigned> DeclSubsts;
  llvm::DenseMap<const Module *, unsigned> ModuleSubsts;
  llvm::DenseMap<const void *, unsigned> TypeSubsts;

  ASTContext &getASTContext() const { return Context.getASTContext(); }

  //===--------------------------------------------------------------------===//
  // Back-reference table helpers (§5.3)
  //===--------------------------------------------------------------------===//

  std::optional<unsigned> findDeclSubst(const Decl *D) const {
    if (!D)
      return std::nullopt;
    auto It = DeclSubsts.find(canonicalizeDeclKey(D));
    if (It == DeclSubsts.end())
      return std::nullopt;
    return It->second;
  }

  std::optional<unsigned> findModuleSubst(const Module *M) const {
    if (!M)
      return std::nullopt;
    auto It = ModuleSubsts.find(M);
    if (It == ModuleSubsts.end())
      return std::nullopt;
    return It->second;
  }

  std::optional<unsigned> findTypeSubst(QualType Canon) const {
    auto It = TypeSubsts.find(Canon.getAsOpaquePtr());
    if (It == TypeSubsts.end())
      return std::nullopt;
    return It->second;
  }

  unsigned registerDeclSubst(const Decl *D) {
    unsigned Id = NextSubstId++;
    if (D)
      DeclSubsts.try_emplace(canonicalizeDeclKey(D), Id);
    return Id;
  }

  unsigned registerModuleSubst(const Module *M) {
    unsigned Id = NextSubstId++;
    if (M)
      ModuleSubsts.try_emplace(M, Id);
    return Id;
  }

  unsigned registerTypeSubst(QualType Canon) {
    unsigned Id = NextSubstId++;
    if (!Canon.isNull())
      TypeSubsts.try_emplace(Canon.getAsOpaquePtr(), Id);
    return Id;
  }

  void emitBackref(unsigned Id) { Out << '#' << Id; }

  //===--------------------------------------------------------------------===//
  // Low-level identifier and integer helpers (§5.1)
  //===--------------------------------------------------------------------===//

  /// Emits `<pos_uint>:<exact_utf8_bytes>`.
  void mangleIdent(StringRef Name) {
    assert(!Name.empty() && "Identifier must be non-empty");
    Out << Name.size() << ':' << Name;
  }

  void mangleIdent(const IdentifierInfo *II) {
    assert(II && "Expected non-null IdentifierInfo");
    mangleIdent(II->getName());
  }

  void mangleSignedInt(int64_t V) {
    if (V < 0) {
      Out << '-';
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
      Out << '-';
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
    Out << "0x" << Buf;
  }

  //===--------------------------------------------------------------------===//
  // Path segment model for longest-prefix `#<k>` compression (§5.1, §5.3)
  //===--------------------------------------------------------------------===//

  struct PathSegment {
    enum Kind {
      K_Module,
      K_Namespace,
      K_FunctionScope,
      K_BlockScope,
      K_Tag,
      K_Decl,
      K_LambdaCtx,
    };

    Kind SegKind;
    const Decl *D = nullptr;
    const Module *Mod = nullptr;

    static PathSegment makeModule(const Module *M) {
      return {K_Module, nullptr, M};
    }
    static PathSegment makeNamespace(const NamespaceDecl *NS) {
      return {K_Namespace, NS, nullptr};
    }
    static PathSegment makeFunctionScope(const FunctionDecl *FD) {
      return {K_FunctionScope, FD, nullptr};
    }
    static PathSegment makeBlockScope(const BlockDecl *BD) {
      return {K_BlockScope, BD, nullptr};
    }
    static PathSegment makeTag(const TagDecl *TD) {
      return {K_Tag, TD, nullptr};
    }
    static PathSegment makeDecl(const NamedDecl *ND) {
      return {K_Decl, ND, nullptr};
    }
    static PathSegment makeLambdaCtx(const NamedDecl *ND) {
      return {K_LambdaCtx, ND, nullptr};
    }

    /// Returns the ClassTemplateDecl if this segment is a class template
    /// specialization (so its template name can be registered/substituted
    /// independently before `<tpl_args>`).
    const ClassTemplateDecl *getClassTemplateHead() const {
      if (const auto *CTSD = dyn_cast_or_null<ClassTemplateSpecializationDecl>(D))
        return CTSD->getSpecializedTemplate();
      return nullptr;
    }

    ArrayRef<TemplateArgument> getTemplateArgs() const {
      if (const auto *CTSD = dyn_cast_or_null<ClassTemplateSpecializationDecl>(D))
        return CTSD->getTemplateArgs().asArray();
      if (const auto *VTSD = dyn_cast_or_null<VarTemplateSpecializationDecl>(D))
        return VTSD->getTemplateArgs().asArray();
      if (const auto *FD = dyn_cast_or_null<FunctionDecl>(D)) {
        if (const TemplateArgumentList *TAL = FD->getTemplateSpecializationArgs())
          return TAL->asArray();
      }
      return {};
    }

    bool hasTemplateArgs() const {
      if (isa_and_nonnull<ClassTemplateSpecializationDecl>(D))
        return true;
      if (isa_and_nonnull<VarTemplateSpecializationDecl>(D))
        return true;
      if (const auto *FD = dyn_cast_or_null<FunctionDecl>(D))
        return FD->getTemplateSpecializationArgs() != nullptr;
      return false;
    }
  };

  void collectScopeSegments(const DeclContext *DC, const Module *OwningMod,
                            const Decl *LambdaCtxDecl,
                            SmallVectorImpl<PathSegment> &Segs) {
    SmallVector<const DeclContext *, 8> Chain;
    bool HitLocalFunction = false;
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
      if (isa<FunctionDecl>(DC)) {
        // `@loc(entity)` encodes the enclosing function's full qualified path,
        // so do not duplicate its enclosing namespaces/classes before `@loc`.
        HitLocalFunction = true;
        break;
      }
      DC = getEffectiveParentContext(DC);
    }
    std::reverse(Chain.begin(), Chain.end());

    if (!HitLocalFunction && OwningMod && !OwningMod->isGlobalModule())
      Segs.push_back(PathSegment::makeModule(OwningMod));

    for (const DeclContext *Elem : Chain) {
      if (const auto *NS = dyn_cast<NamespaceDecl>(Elem))
        Segs.push_back(PathSegment::makeNamespace(NS));
      else if (const auto *TD = dyn_cast<TagDecl>(Elem))
        Segs.push_back(PathSegment::makeTag(TD));
      else if (const auto *FD = dyn_cast<FunctionDecl>(Elem))
        Segs.push_back(PathSegment::makeFunctionScope(FD));
      else if (const auto *BD = dyn_cast<BlockDecl>(Elem))
        Segs.push_back(PathSegment::makeBlockScope(BD));
      else if (const auto *ND = dyn_cast<NamedDecl>(Elem))
        Segs.push_back(PathSegment::makeDecl(ND));
    }

    if (LambdaCtxDecl) {
      if (const auto *ND = dyn_cast<NamedDecl>(LambdaCtxDecl)) {
        bool NeedCtx = isa<FieldDecl>(ND) || isa<ParmVarDecl>(ND);
        if (!NeedCtx) {
          if (const auto *VD = dyn_cast<VarDecl>(ND))
            NeedCtx = !VD->isLocalVarDecl();
        }
        if (NeedCtx && ND->getIdentifier())
          Segs.push_back(PathSegment::makeLambdaCtx(ND));
      }
    }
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

  /// Mangles the 49 §5.2 operator names after `@op:`.
  void mangleOperatorName(OverloadedOperatorKind Op, bool IsUnary = false) {
    Out << "@op:";
    switch (Op) {
    case OO_New:                 Out << "new"; return;
    case OO_Array_New:           Out << "new_arr"; return;
    case OO_Delete:              Out << "del"; return;
    case OO_Array_Delete:        Out << "del_arr"; return;
    case OO_Plus:                Out << (IsUnary ? "pos" : "add"); return;
    case OO_Minus:               Out << (IsUnary ? "neg" : "sub"); return;
    case OO_Star:                Out << (IsUnary ? "deref" : "mul"); return;
    case OO_Slash:               Out << "div"; return;
    case OO_Percent:             Out << "mod"; return;
    case OO_Amp:                 Out << (IsUnary ? "addr" : "bitand"); return;
    case OO_Pipe:                Out << "bitor"; return;
    case OO_Caret:               Out << "bitxor"; return;
    case OO_Tilde:               Out << "bitnot"; return;
    case OO_Exclaim:             Out << "not"; return;
    case OO_Equal:               Out << "assign"; return;
    case OO_PlusEqual:           Out << "add_eq"; return;
    case OO_MinusEqual:          Out << "sub_eq"; return;
    case OO_StarEqual:           Out << "mul_eq"; return;
    case OO_SlashEqual:          Out << "div_eq"; return;
    case OO_PercentEqual:        Out << "mod_eq"; return;
    case OO_AmpEqual:            Out << "and_eq"; return;
    case OO_PipeEqual:           Out << "or_eq"; return;
    case OO_CaretEqual:          Out << "xor_eq"; return;
    case OO_LessLessEqual:       Out << "shl_eq"; return;
    case OO_GreaterGreaterEqual: Out << "shr_eq"; return;
    case OO_Less:                Out << "lt"; return;
    case OO_Greater:             Out << "gt"; return;
    case OO_EqualEqual:          Out << "eq"; return;
    case OO_ExclaimEqual:        Out << "ne"; return;
    case OO_LessEqual:           Out << "le"; return;
    case OO_GreaterEqual:        Out << "ge"; return;
    case OO_Spaceship:           Out << "cmp"; return;
    case OO_LessLess:            Out << "shl"; return;
    case OO_GreaterGreater:      Out << "shr"; return;
    case OO_AmpAmp:              Out << "and"; return;
    case OO_PipePipe:            Out << "or"; return;
    case OO_PlusPlus:            Out << "inc"; return;
    case OO_MinusMinus:          Out << "dec"; return;
    case OO_Comma:               Out << "comma"; return;
    case OO_ArrowStar:           Out << "memptr"; return;
    case OO_Arrow:               Out << "arrow"; return;
    case OO_Call:                Out << "call"; return;
    case OO_Subscript:           Out << "index"; return;
    case OO_Coawait:             Out << "await"; return;
    case OO_Conditional:         Out << "cond"; return;
    case OO_None:
    case NUM_OVERLOADED_OPERATORS:
      llvm_unreachable("Invalid overloaded operator kind");
    }
    llvm_unreachable("Unhandled OverloadedOperatorKind");
  }

  void mangleDiscriminatorIfNeeded(const NamedDecl *ND) {
    unsigned Disc = 0;
    if (getEffectiveDeclContext(ND)->isFunctionOrMethod() &&
        Context.getNextDiscriminator(ND, Disc)) {
      Out << "@d" << Disc;
    }
  }

  void mangleTagBaseName(const TagDecl *TD) {
    if (const auto *CXXRD = dyn_cast<CXXRecordDecl>(TD)) {
      if (CXXRD->isLambda()) {
        Out << "@lam(";
        unsigned Num = CXXRD->getLambdaManglingNumber();
        if (!Num)
          Num = Context.getAnonymousStructId(CXXRD);
        Out << Num << ',';
        mangleLambdaSignature(CXXRD);
        Out << ')';
        return;
      }
    }

    if (const IdentifierInfo *II = TD->getIdentifier()) {
      mangleIdent(II);
    } else if (const TypedefNameDecl *TND = TD->getTypedefNameForAnonDecl()) {
      mangleIdent(TND->getIdentifier());
    } else {
      Out << "@unnamed(" << Context.getAnonymousStructId(TD) << ')';
    }
  }

  void mangleUnqualifiedName(const NamedDecl *ND) {
    if (isa<CXXConstructorDecl>(ND)) {
      Out << "@ctor";
      return;
    }

    if (isa<CXXDestructorDecl>(ND)) {
      Out << "@dtor";
      return;
    }

    if (const auto *DD = dyn_cast<DecompositionDecl>(ND)) {
      Out << "@decomp(";
      bool First = true;
      for (const BindingDecl *BD : DD->bindings()) {
        if (!First)
          Out << ',';
        First = false;
        mangleIdent(BD->getIdentifier());
      }
      Out << ')';
      return;
    }

    if (const auto *TD = dyn_cast<TagDecl>(ND)) {
      mangleTagBaseName(TD);
      return;
    }

    DeclarationName Name = ND->getDeclName();
    switch (Name.getNameKind()) {
    case DeclarationName::Identifier:
      if (const IdentifierInfo *II = Name.getAsIdentifierInfo()) {
        mangleIdent(II);
      } else {
        Out << "@unnamed(" << Context.getAnonymousStructId(ND) << ')';
      }
      return;

    case DeclarationName::CXXOperatorName:
      mangleOperatorName(Name.getCXXOverloadedOperator(),
                         isUnaryOperatorDecl(ND));
      return;

    case DeclarationName::CXXConversionFunctionName: {
      Out << "@conv<";
      QualType ConvTy = Name.getCXXNameType();
      if (const auto *ConvD = dyn_cast<CXXConversionDecl>(ND))
        ConvTy = ConvD->getConversionType();
      mangleType(ConvTy);
      Out << '>';
      return;
    }

    case DeclarationName::CXXLiteralOperatorName:
      Out << "@lit:";
      mangleIdent(Name.getCXXLiteralIdentifier());
      return;

    case DeclarationName::CXXDeductionGuideName:
      Out << "@guide";
      return;

    case DeclarationName::CXXConstructorName:
      Out << "@ctor";
      return;

    case DeclarationName::CXXDestructorName:
      Out << "@dtor";
      return;

    case DeclarationName::ObjCZeroArgSelector:
    case DeclarationName::ObjCOneArgSelector:
    case DeclarationName::ObjCMultiArgSelector: {
      std::string S = Name.getAsString();
      if (!S.empty())
        mangleIdent(S);
      else
        Out << "@unnamed(" << Context.getAnonymousStructId(ND) << ')';
      return;
    }

    case DeclarationName::CXXUsingDirective:
      Out << "@unnamed(0)";
      return;
    }
    llvm_unreachable("Unhandled DeclarationName::NameKind");
  }

  void emitSegment(const PathSegment &Seg, bool ShouldRegister) {
    switch (Seg.SegKind) {
    case PathSegment::K_Module:
      Out << "@mod(";
      mangleModuleName(Seg.Mod);
      Out << ')';
      if (ShouldRegister)
        registerModuleSubst(Seg.Mod);
      return;

    case PathSegment::K_Namespace: {
      const auto *NS = cast<NamespaceDecl>(Seg.D);
      if (NS->isAnonymousNamespace())
        Out << "@anon";
      else
        mangleIdent(NS->getIdentifier());
      if (ShouldRegister)
        registerDeclSubst(NS);
      return;
    }

    case PathSegment::K_FunctionScope: {
      const auto *FD = cast<FunctionDecl>(Seg.D);
      Out << "@loc(";
      GlobalDecl EnclosingGD;
      if (const auto *CD = dyn_cast<CXXConstructorDecl>(FD))
        EnclosingGD = GlobalDecl(CD, Ctor_Complete);
      else if (const auto *DD = dyn_cast<CXXDestructorDecl>(FD))
        EnclosingGD = GlobalDecl(DD, Dtor_Unified);
      else
        EnclosingGD = GlobalDecl(FD);
      mangleEncoding(EnclosingGD);
      Out << ')';
      if (ShouldRegister)
        registerDeclSubst(FD);
      return;
    }

    case PathSegment::K_BlockScope: {
      const auto *BD = cast<BlockDecl>(Seg.D);
      Out << "@unnamed(" << Context.getBlockId(BD, /*Local=*/true) << ')';
      if (ShouldRegister)
        registerDeclSubst(BD);
      return;
    }

    case PathSegment::K_LambdaCtx: {
      const auto *ND = cast<NamedDecl>(Seg.D);
      mangleIdent(ND->getIdentifier());
      if (ShouldRegister)
        registerDeclSubst(ND);
      return;
    }

    case PathSegment::K_Tag: {
      const auto *TD = cast<TagDecl>(Seg.D);
      mangleTagBaseName(TD);
      if (const auto *CTSD = dyn_cast<ClassTemplateSpecializationDecl>(TD)) {
        // §5.3: register template name first, then `<args>` specialization.
        if (ShouldRegister)
          registerDeclSubst(CTSD->getSpecializedTemplate());
        mangleTemplateArgs(CTSD->getTemplateArgs().asArray());
      }
      mangleDiscriminatorIfNeeded(TD);
      if (ShouldRegister)
        registerDeclSubst(TD);
      return;
    }

    case PathSegment::K_Decl: {
      const auto *ND = cast<NamedDecl>(Seg.D);
      mangleUnqualifiedName(ND);
      if (Seg.hasTemplateArgs()) {
        if (ShouldRegister) {
          if (const auto *CTD = Seg.getClassTemplateHead())
            registerDeclSubst(CTD);
          else
            registerDeclSubst(nullptr);
        }
        mangleTemplateArgs(Seg.getTemplateArgs());
      }
      mangleDiscriminatorIfNeeded(ND);
      if (ShouldRegister)
        registerDeclSubst(ND);
      return;
    }
    }
  }

  /// Emits a `decl_path` (`RegisterFinal == false`) or `type_path`
  /// (`RegisterFinal == true`) with longest-prefix `#<k>` compression.
  void manglePathSegments(ArrayRef<PathSegment> Segs, bool RegisterFinal) {
    assert(!Segs.empty() && "Path must contain at least one segment");
    const size_t N = Segs.size();
    const size_t EligibleCount = RegisterFinal ? N : (N > 0 ? N - 1 : 0);

    // Search longest already-registered prefix from right to left.
    size_t StartIdx = 0;
    bool EmittedHead = false;

    for (size_t I = EligibleCount; I > 0; --I) {
      const PathSegment &Seg = Segs[I - 1];

      // 1. Check full segment match.
      std::optional<unsigned> FullMatch;
      if (Seg.SegKind == PathSegment::K_Module)
        FullMatch = findModuleSubst(Seg.Mod);
      else
        FullMatch = findDeclSubst(Seg.D);

      if (FullMatch) {
        emitBackref(*FullMatch);
        StartIdx = I;
        EmittedHead = true;
        break;
      }

      // 2. For a class template specialization, check template-head match
      //    (`#k<args>`).
      if (const ClassTemplateDecl *CTD = Seg.getClassTemplateHead()) {
        if (std::optional<unsigned> TplMatch = findDeclSubst(CTD)) {
          emitBackref(*TplMatch);
          mangleTemplateArgs(Seg.getTemplateArgs());
          if (const auto *ND = dyn_cast_or_null<NamedDecl>(Seg.D))
            mangleDiscriminatorIfNeeded(ND);
          registerDeclSubst(Seg.D);
          StartIdx = I;
          EmittedHead = true;
          break;
        }
      }
    }

    for (size_t I = StartIdx; I < N; ++I) {
      if (EmittedHead || I > StartIdx)
        Out << '.';
      bool ShouldRegister = (I + 1 < N) || RegisterFinal;
      emitSegment(Segs[I], ShouldRegister);
      EmittedHead = true;
    }
  }

public:
  NocturneNameMangler(NocturneMangleContextImpl &C, raw_ostream &Out,
                      bool NormalizeIntegers = false)
      : Context(C), Out(Out), NormalizeIntegers(NormalizeIntegers) {}

  void mangleModuleName(const Module *M) {
    if (!M) {
      Out << "1:_";
      return;
    }
    std::string Full = M->getFullModuleName();
    StringRef S(Full);
    bool First = true;
    while (!S.empty()) {
      size_t Dot = S.find('.');
      StringRef Part = (Dot == StringRef::npos) ? S : S.substr(0, Dot);
      if (!Part.empty()) {
        if (!First)
          Out << '.';
        First = false;
        mangleIdent(Part);
      }
      if (Dot == StringRef::npos)
        break;
      S = S.substr(Dot + 1);
    }
    if (First)
      Out << "1:_";
  }

  /// Mangles `type_path` for a tag (record/enum), registering all prefixes
  /// including the final tag.
  void mangleTypePath(const TagDecl *TD) {
    const Decl *LambdaCtx = nullptr;
    if (const auto *CXXRD = dyn_cast<CXXRecordDecl>(TD))
      if (CXXRD->isLambda())
        LambdaCtx = CXXRD->getLambdaContextDecl();

    SmallVector<PathSegment, 8> Segs;
    collectScopeSegments(getEffectiveDeclContext(TD),
                         TD->getOwningModuleForLinkage(), LambdaCtx, Segs);
    Segs.push_back(PathSegment::makeTag(TD));
    manglePathSegments(Segs, /*RegisterFinal=*/true);
  }

  /// Mangles `decl_path` for a declaration, registering scope prefixes only
  /// (excluding the final non-type decl name per §5.3).
  void mangleDeclPath(const NamedDecl *ND) {
    if (const auto *USD = dyn_cast<UsingShadowDecl>(ND))
      ND = USD->getUnderlyingDecl();

    const Decl *LambdaCtx = nullptr;
    if (const auto *CXXRD = dyn_cast<CXXRecordDecl>(ND))
      if (CXXRD->isLambda())
        LambdaCtx = CXXRD->getLambdaContextDecl();

    SmallVector<PathSegment, 8> Segs;
    collectScopeSegments(getEffectiveDeclContext(ND),
                         ND->getOwningModuleForLinkage(), LambdaCtx, Segs);

    // For a C++17 deduction guide, qualify with the deduced template so guides
    // for distinct templates in the same scope never collide.
    if (ND->getDeclName().getNameKind() ==
        DeclarationName::CXXDeductionGuideName) {
      if (const TemplateDecl *TD =
              ND->getDeclName().getCXXDeductionGuideTemplate()) {
        Segs.push_back(PathSegment::makeDecl(TD));
      }
    }

    if (const auto *TD = dyn_cast<TagDecl>(ND))
      Segs.push_back(PathSegment::makeTag(TD));
    else
      Segs.push_back(PathSegment::makeDecl(ND));

    manglePathSegments(Segs, /*RegisterFinal=*/false);
  }

  //===--------------------------------------------------------------------===//
  // Function signatures and entities (§5.1)
  //===--------------------------------------------------------------------===//

  void mangleMethodQuals(const FunctionProtoType *FPT,
                         bool IsExplicitObjectMethod) {
    Qualifiers MQ = FPT->getMethodQuals();
    RefQualifierKind RQ = FPT->getRefQualifier();
    bool IsNoexcept = FPT->isNothrow(/*ResultIfDependent=*/false);

    if (MQ.hasConst())
      Out << 'c';
    if (MQ.hasVolatile())
      Out << 'v';
    if (MQ.hasRestrict())
      Out << 'r';
    if (RQ == RQ_LValue)
      Out << '&';
    else if (RQ == RQ_RValue)
      Out << "&&";
    if (IsNoexcept)
      Out << 'n';
    if (IsExplicitObjectMethod)
      Out << 't';
  }

  void mangleParamList(const FunctionProtoType *FPT) {
    bool First = true;
    for (QualType ParamTy : FPT->param_types()) {
      if (!First)
        Out << ',';
      First = false;
      mangleType(ParamTy);
    }
    if (FPT->isVariadic()) {
      if (!First)
        Out << ",...";
      else
        Out << "...";
    }
  }

  void mangleSignature(const FunctionProtoType *FPT,
                       bool IsExplicitObjectMethod, bool IncludeReturn) {
    Out << '(';
    if (FPT)
      mangleParamList(FPT);
    Out << ')';
    if (FPT)
      mangleMethodQuals(FPT, IsExplicitObjectMethod);
    if (IncludeReturn && FPT) {
      Out << "->";
      mangleType(FPT->getReturnType());
    }
  }

  void mangleLambdaSignature(const CXXRecordDecl *Lambda) {
    const CXXMethodDecl *CallOp = Lambda->getLambdaCallOperator();
    if (!CallOp) {
      Out << "()";
      return;
    }
    const auto *FPT = CallOp->getType()->getAs<FunctionProtoType>();
    mangleSignature(FPT, CallOp->isExplicitObjectMemberFunction(),
                    /*IncludeReturn=*/false);
  }

  /// Mangles `entity := decl_path [ sig ]` (`@dtor` has no `sig`).
  void mangleEncoding(GlobalDecl GD) {
    const auto *ND = cast<NamedDecl>(GD.getDecl());
    mangleDeclPath(ND);

    // Unified destructor has no signature (§1.2, §5.1).
    if (isa<CXXDestructorDecl>(ND))
      return;

    if (const auto *FD = dyn_cast<FunctionDecl>(ND)) {
      const auto *FT = FD->getType()->getAs<FunctionType>();
      bool IsTemplateSpec = FD->getTemplateSpecializationArgs() != nullptr;
      bool IsSpecialReturn =
          isa<CXXConstructorDecl>(FD) || isa<CXXConversionDecl>(FD);
      bool IncludeReturn = IsTemplateSpec && !IsSpecialReturn && FT != nullptr;

      bool IsExplicitObj = false;
      if (const auto *MD = dyn_cast<CXXMethodDecl>(FD))
        IsExplicitObj = MD->isExplicitObjectMemberFunction();

      if (const auto *FPT = dyn_cast_or_null<FunctionProtoType>(FT)) {
        mangleSignature(FPT, IsExplicitObj, IncludeReturn);
      } else if (FT) {
        Out << "()";
        if (IncludeReturn) {
          Out << "->";
          mangleType(FT->getReturnType());
        }
      }
    }
  }

  //===--------------------------------------------------------------------===//
  // Template names, template arguments, values, and expressions (§5.1)
  //===--------------------------------------------------------------------===//

  void mangleNestedNameSpecifierType(NestedNameSpecifier NNS) {
    if (!NNS) {
      Out << "void";
      return;
    }
    switch (NNS.getKind()) {
    case NestedNameSpecifier::Kind::Type:
      mangleType(QualType(NNS.getAsType(), 0));
      return;
    case NestedNameSpecifier::Kind::MicrosoftSuper:
      if (const CXXRecordDecl *RD = NNS.getAsMicrosoftSuper()) {
        mangleType(getASTContext().getCanonicalTagType(RD));
        return;
      }
      Out << "void";
      return;
    case NestedNameSpecifier::Kind::Namespace: {
      auto [NS, Prefix] = NNS.getAsNamespaceAndPrefix();
      SmallVector<PathSegment, 4> Segs;
      collectScopeSegments(NS->getNamespace(), nullptr, nullptr, Segs);
      if (Segs.empty()) {
        Out << "void";
        return;
      }
      Out << "t(";
      manglePathSegments(Segs, /*RegisterFinal=*/true);
      Out << ')';
      return;
    }
    case NestedNameSpecifier::Kind::Null:
    case NestedNameSpecifier::Kind::Global:
      Out << "void";
      return;
    }
  }

  void mangleTemplateName(TemplateName TN) {
    if (TN.isNull()) {
      Out << "@unnamed(0)";
      return;
    }

    switch (TN.getKind()) {
    case TemplateName::Template:
    case TemplateName::UsingTemplate:
    case TemplateName::DeducedTemplate: {
      const TemplateDecl *TD = TN.getAsTemplateDecl();
      if (!TD) {
        Out << "@unnamed(0)";
        return;
      }
      if (const auto *TTPD = dyn_cast<TemplateTemplateParmDecl>(TD)) {
        Out << "@tp(" << TTPD->getDepth() << ',' << TTPD->getIndex() << ')';
        return;
      }
      mangleDeclPath(TD);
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
      Out << "@tpack(" << Pack->getIndex() << ')';
      return;
    }
    case TemplateName::DependentTemplate: {
      const DependentTemplateName *DTN = TN.getAsDependentTemplateName();
      Out << "@dep(";
      mangleNestedNameSpecifierType(DTN->getQualifier());
      Out << ',';
      IdentifierOrOverloadedOperator Name = DTN->getName();
      if (const IdentifierInfo *II = Name.getIdentifier())
        mangleIdent(II);
      else
        mangleOperatorName(Name.getOperator());
      Out << ')';
      return;
    }
    case TemplateName::OverloadedTemplate: {
      const OverloadedTemplateStorage *OTS = TN.getAsOverloadedTemplate();
      if (OTS->size() > 0)
        mangleDeclPath(*OTS->begin());
      else
        Out << "@unnamed(0)";
      return;
    }
    case TemplateName::AssumedTemplate:
      Out << "@unnamed(0)";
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
      mangleAPSInt(Val.getInt());
      return;
    case APValue::Float:
      mangleAPFloatHex(Val.getFloat());
      return;
    case APValue::FixedPoint:
      mangleAPSInt(Val.getFixedPoint().getValue());
      return;
    case APValue::ComplexInt:
      Out << '{';
      mangleAPSInt(Val.getComplexIntReal());
      Out << ',';
      mangleAPSInt(Val.getComplexIntImag());
      Out << '}';
      return;
    case APValue::ComplexFloat:
      Out << '{';
      mangleAPFloatHex(Val.getComplexFloatReal());
      Out << ',';
      mangleAPFloatHex(Val.getComplexFloatImag());
      Out << '}';
      return;
    case APValue::LValue: {
      if (Val.isNullPointer()) {
        Out << "null";
        return;
      }
      Out << '&';
      APValue::LValueBase Base = Val.getLValueBase();
      if (const auto *VD = Base.dyn_cast<const ValueDecl *>()) {
        if (const auto *FD = dyn_cast<FunctionDecl>(VD))
          mangleEncoding(GlobalDecl(FD));
        else
          mangleDeclPath(VD);
      } else if (const auto *E = Base.dyn_cast<const Expr *>()) {
        mangleExpr(E);
      } else {
        Out << "null";
      }
      int64_t Off = Val.getLValueOffset().getQuantity();
      if (Off != 0) {
        Out << '+';
        mangleSignedInt(Off);
      }
      return;
    }
    case APValue::Vector: {
      unsigned N = Val.getVectorLength();
      QualType ElemTy =
          Ty->isVectorType() ? Ty->castAs<VectorType>()->getElementType() : Ty;
      Out << '{';
      for (unsigned I = 0; I < N; ++I) {
        if (I)
          Out << ',';
        mangleAPValue(Val.getVectorElt(I), ElemTy);
      }
      Out << '}';
      return;
    }
    case APValue::Matrix: {
      unsigned Total = Val.getMatrixNumElements();
      QualType ElemTy = Ty->isMatrixType()
                            ? Ty->castAs<MatrixType>()->getElementType()
                            : Ty;
      Out << '{';
      for (unsigned I = 0; I < Total; ++I) {
        if (I)
          Out << ',';
        mangleAPValue(Val.getMatrixElt(I), ElemTy);
      }
      Out << '}';
      return;
    }
    case APValue::Array: {
      unsigned Init = Val.getArrayInitializedElts();
      QualType ElemTy =
          Ty->isArrayType() ? Ty->castAsArrayTypeUnsafe()->getElementType()
                            : Ty;
      Out << '{';
      for (unsigned I = 0; I < Init; ++I) {
        if (I)
          Out << ',';
        mangleAPValue(Val.getArrayInitializedElt(I), ElemTy);
      }
      if (Val.hasArrayFiller()) {
        if (Init)
          Out << ',';
        Out << "...";
        mangleAPValue(Val.getArrayFiller(), ElemTy);
      }
      Out << '}';
      return;
    }
    case APValue::Struct: {
      Out << '{';
      bool First = true;
      const CXXRecordDecl *RD = Ty.isNull() ? nullptr : Ty->getAsCXXRecordDecl();
      unsigned NumBases = Val.getStructNumBases();
      if (RD) {
        unsigned BIdx = 0;
        for (const CXXBaseSpecifier &BS : RD->bases()) {
          if (BIdx < NumBases) {
            if (!First)
              Out << ',';
            First = false;
            mangleAPValue(Val.getStructBase(BIdx), BS.getType());
          }
          ++BIdx;
        }
      } else {
        for (unsigned I = 0; I < NumBases; ++I) {
          if (!First)
            Out << ',';
          First = false;
          mangleAPValue(Val.getStructBase(I), QualType());
        }
      }
      const RecordDecl *RecD = Ty.isNull() ? nullptr : Ty->getAsRecordDecl();
      unsigned NumFields = Val.getStructNumFields();
      if (RecD) {
        unsigned FIdx = 0;
        for (const FieldDecl *FD : RecD->fields()) {
          if (FIdx < NumFields) {
            if (!First)
              Out << ',';
            First = false;
            mangleAPValue(Val.getStructField(FIdx), FD->getType());
          }
          ++FIdx;
        }
      } else {
        for (unsigned I = 0; I < NumFields; ++I) {
          if (!First)
            Out << ',';
          First = false;
          mangleAPValue(Val.getStructField(I), QualType());
        }
      }
      Out << '}';
      return;
    }
    case APValue::Union: {
      Out << '{';
      if (const FieldDecl *FD = Val.getUnionField()) {
        if (const IdentifierInfo *II = FD->getIdentifier())
          mangleIdent(II);
        else
          Out << FD->getFieldIndex();
        Out << '=';
        mangleAPValue(Val.getUnionValue(), FD->getType());
      }
      Out << '}';
      return;
    }
    case APValue::MemberPointer: {
      if (const ValueDecl *D = Val.getMemberPointerDecl()) {
        Out << '&';
        if (const auto *FD = dyn_cast<FunctionDecl>(D))
          mangleEncoding(GlobalDecl(FD));
        else
          mangleDeclPath(D);
      } else {
        Out << "null";
      }
      return;
    }
    case APValue::AddrLabelDiff:
      Out << "undef";
      return;
    }
  }

  void mangleExpr(const Expr *E) {
    if (!E) {
      Out << "@e(null)";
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
      mangleAPIntUnsigned(IL->getValue());
      return;
    }
    if (const auto *BL = dyn_cast<CXXBoolLiteralExpr>(E)) {
      Out << (BL->getValue() ? "true" : "false");
      return;
    }
    if (const auto *CL = dyn_cast<CharacterLiteral>(E)) {
      Out << CL->getValue();
      return;
    }
    if (const auto *FL = dyn_cast<FloatingLiteral>(E)) {
      mangleAPFloatHex(FL->getValue());
      return;
    }
    if (isa<CXXNullPtrLiteralExpr>(E)) {
      Out << "null";
      return;
    }
    if (const auto *DRE = dyn_cast<DeclRefExpr>(E)) {
      const ValueDecl *D = DRE->getDecl();
      if (const auto *NTTP = dyn_cast<NonTypeTemplateParmDecl>(D)) {
        Out << "@e(nttp," << NTTP->getDepth() << ',' << NTTP->getIndex() << ')';
        return;
      }
      Out << "@e(ref,";
      if (const auto *FD = dyn_cast<FunctionDecl>(D))
        mangleEncoding(GlobalDecl(FD));
      else
        mangleDeclPath(D);
      Out << ')';
      return;
    }
    if (const auto *UO = dyn_cast<UnaryOperator>(E)) {
      Out << "@e(uop," << static_cast<unsigned>(UO->getOpcode()) << ',';
      mangleExpr(UO->getSubExpr());
      Out << ')';
      return;
    }
    if (const auto *BO = dyn_cast<BinaryOperator>(E)) {
      Out << "@e(bop," << static_cast<unsigned>(BO->getOpcode()) << ',';
      mangleExpr(BO->getLHS());
      Out << ',';
      mangleExpr(BO->getRHS());
      Out << ')';
      return;
    }
    if (const auto *CO = dyn_cast<ConditionalOperator>(E)) {
      Out << "@e(cond,";
      mangleExpr(CO->getCond());
      Out << ',';
      mangleExpr(CO->getTrueExpr());
      Out << ',';
      mangleExpr(CO->getFalseExpr());
      Out << ')';
      return;
    }
    if (const auto *CE = dyn_cast<CallExpr>(E)) {
      Out << "@e(call,";
      mangleExpr(CE->getCallee());
      for (const Expr *Arg : CE->arguments()) {
        Out << ',';
        mangleExpr(Arg);
      }
      Out << ')';
      return;
    }
    if (const auto *EC = dyn_cast<ExplicitCastExpr>(E)) {
      Out << "@e(cast,";
      mangleType(EC->getTypeAsWritten());
      Out << ',';
      mangleExpr(EC->getSubExpr());
      Out << ')';
      return;
    }
    if (const auto *UETT = dyn_cast<UnaryExprOrTypeTraitExpr>(E)) {
      Out << "@e(trait," << static_cast<unsigned>(UETT->getKind()) << ',';
      if (UETT->isArgumentType()) {
        Out << "ty,";
        mangleType(UETT->getArgumentType());
      } else {
        Out << "ex,";
        mangleExpr(UETT->getArgumentExpr());
      }
      Out << ')';
      return;
    }
    if (const auto *SOPE = dyn_cast<SizeOfPackExpr>(E)) {
      Out << "@e(packlen,";
      if (const NamedDecl *Pack = SOPE->getPack()) {
        if (const auto *TTP = dyn_cast<TemplateTypeParmDecl>(Pack))
          Out << TTP->getDepth() << ',' << TTP->getIndex();
        else if (const auto *NTTP = dyn_cast<NonTypeTemplateParmDecl>(Pack))
          Out << NTTP->getDepth() << ',' << NTTP->getIndex();
        else if (const auto *TTTP = dyn_cast<TemplateTemplateParmDecl>(Pack))
          Out << TTTP->getDepth() << ',' << TTTP->getIndex();
        else if (const IdentifierInfo *II = Pack->getIdentifier())
          mangleIdent(II);
        else
          Out << '0';
      } else {
        Out << '0';
      }
      Out << ')';
      return;
    }
    if (const auto *ME = dyn_cast<MemberExpr>(E)) {
      Out << "@e(mem,";
      mangleExpr(ME->getBase());
      Out << ',';
      mangleUnqualifiedName(ME->getMemberDecl());
      Out << ')';
      return;
    }
    if (const auto *DSME = dyn_cast<CXXDependentScopeMemberExpr>(E)) {
      Out << "@e(dmem,";
      if (!DSME->isImplicitAccess())
        mangleExpr(DSME->getBase());
      else
        Out << "null";
      Out << ',';
      DeclarationName DN = DSME->getMemberNameInfo().getName();
      if (const IdentifierInfo *II = DN.getAsIdentifierInfo())
        mangleIdent(II);
      else if (DN.getNameKind() == DeclarationName::CXXOperatorName)
        mangleOperatorName(DN.getCXXOverloadedOperator());
      else
        Out << '0';
      Out << ')';
      return;
    }
    if (const auto *DSDRE = dyn_cast<DependentScopeDeclRefExpr>(E)) {
      Out << "@e(dref,";
      mangleNestedNameSpecifierType(DSDRE->getQualifier());
      Out << ',';
      DeclarationName DN = DSDRE->getDeclName();
      if (const IdentifierInfo *II = DN.getAsIdentifierInfo())
        mangleIdent(II);
      else if (DN.getNameKind() == DeclarationName::CXXOperatorName)
        mangleOperatorName(DN.getCXXOverloadedOperator());
      else
        Out << '0';
      Out << ')';
      return;
    }
    if (const auto *ULE = dyn_cast<UnresolvedLookupExpr>(E)) {
      Out << "@e(ulookup,";
      DeclarationName DN = ULE->getName();
      if (const IdentifierInfo *II = DN.getAsIdentifierInfo())
        mangleIdent(II);
      else if (DN.getNameKind() == DeclarationName::CXXOperatorName)
        mangleOperatorName(DN.getCXXOverloadedOperator());
      else
        Out << '0';
      Out << ')';
      return;
    }
    if (const auto *PEE = dyn_cast<PackExpansionExpr>(E)) {
      Out << "@e(pexp,";
      mangleExpr(PEE->getPattern());
      Out << ')';
      return;
    }
    if (const auto *FE = dyn_cast<CXXFoldExpr>(E)) {
      Out << "@e(fold," << static_cast<unsigned>(FE->getOperator()) << ',';
      if (FE->getLHS())
        mangleExpr(FE->getLHS());
      else
        Out << "null";
      Out << ',';
      if (FE->getRHS())
        mangleExpr(FE->getRHS());
      else
        Out << "null";
      Out << ')';
      return;
    }
    if (const auto *TE = dyn_cast<CXXTypeidExpr>(E)) {
      Out << "@e(typeid,";
      if (TE->isTypeOperand()) {
        Out << "ty,";
        mangleType(TE->getTypeOperand(getASTContext()));
      } else {
        Out << "ex,";
        mangleExpr(TE->getExprOperand());
      }
      Out << ')';
      return;
    }
    if (const auto *ILE = dyn_cast<InitListExpr>(E)) {
      Out << "@e(init";
      for (const Expr *Init : ILE->inits()) {
        Out << ',';
        mangleExpr(Init);
      }
      Out << ')';
      return;
    }
    if (const auto *CCE = dyn_cast<CXXConstructExpr>(E)) {
      Out << "@e(ctor,";
      mangleType(CCE->getType());
      for (const Expr *Arg : CCE->arguments()) {
        Out << ',';
        mangleExpr(Arg);
      }
      Out << ')';
      return;
    }
    if (const auto *UCE = dyn_cast<CXXUnresolvedConstructExpr>(E)) {
      Out << "@e(ctor,";
      mangleType(UCE->getTypeAsWritten());
      for (const Expr *Arg : UCE->arguments()) {
        Out << ',';
        mangleExpr(Arg);
      }
      Out << ')';
      return;
    }

    Out << "@e(k," << static_cast<unsigned>(E->getStmtClass()) << ',';
    if (!E->getType().isNull())
      mangleType(E->getType());
    else
      Out << "void";
    Out << ')';
  }

  void mangleTemplateArg(const TemplateArgument &Arg) {
    switch (Arg.getKind()) {
    case TemplateArgument::Null:
      Out << "@val(void,null)";
      return;
    case TemplateArgument::Type:
      mangleType(Arg.getAsType());
      return;
    case TemplateArgument::Integral:
      Out << "@val(";
      mangleType(Arg.getIntegralType());
      Out << ',';
      mangleAPSInt(Arg.getAsIntegral());
      Out << ')';
      return;
    case TemplateArgument::NullPtr:
      Out << "@val(";
      mangleType(Arg.getNullPtrType());
      Out << ",null)";
      return;
    case TemplateArgument::Declaration: {
      const ValueDecl *D = Arg.getAsDecl();
      Out << "@val(";
      mangleType(Arg.getParamTypeForDecl());
      Out << ",&";
      if (const auto *FD = dyn_cast<FunctionDecl>(D))
        mangleEncoding(GlobalDecl(FD));
      else
        mangleDeclPath(D);
      Out << ')';
      return;
    }
    case TemplateArgument::StructuralValue:
      Out << "@val(";
      mangleType(Arg.getStructuralValueType());
      Out << ',';
      mangleAPValue(Arg.getAsStructuralValue(), Arg.getStructuralValueType());
      Out << ')';
      return;
    case TemplateArgument::Template:
      Out << "@tmpl(";
      mangleTemplateName(Arg.getAsTemplate());
      Out << ')';
      return;
    case TemplateArgument::TemplateExpansion:
      Out << "@pack(@tmpl(";
      mangleTemplateName(Arg.getAsTemplateOrTemplatePattern());
      Out << "))";
      return;
    case TemplateArgument::Expression: {
      const Expr *E = Arg.getAsExpr();
      Out << "@val(";
      if (E && !E->getType().isNull())
        mangleType(E->getType());
      else
        Out << "auto_t";
      Out << ',';
      mangleExpr(E);
      Out << ')';
      return;
    }
    case TemplateArgument::Pack:
      Out << "@pack(";
      {
        bool First = true;
        for (const TemplateArgument &Elem : Arg.pack_elements()) {
          if (!First)
            Out << ',';
          First = false;
          mangleTemplateArg(Elem);
        }
      }
      Out << ')';
      return;
    }
  }

  void mangleTemplateArgs(ArrayRef<TemplateArgument> Args) {
    Out << '<';
    bool First = true;
    for (const TemplateArgument &Arg : Args) {
      if (!First)
        Out << ',';
      First = false;
      mangleTemplateArg(Arg);
    }
    Out << '>';
  }

  //===--------------------------------------------------------------------===//
  // Type mangling with bottom-up `#<k>` back-references (§5.2, §5.3)
  //===--------------------------------------------------------------------===//

  void mangleBuiltinType(const BuiltinType *T) {
    if (NormalizeIntegers && T->isInteger() &&
        T->getKind() != BuiltinType::Bool) {
      uint64_t Bits = getASTContext().getTypeSize(T);
      if (T->isSignedInteger() && Bits == 8)
        Out << "s8";
      else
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
    case BuiltinType::Int32:     Out << "i32";    return;
    case BuiltinType::UInt32:    Out << "u32";    return;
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
      Out << "void";
      return;
    }
  }

  /// Strips transparent sugar / deduced wrappers before checking or registering
  /// type substitutions so we never register a wrapper that emits no syntax.
  QualType unwrapTransparentType(QualType T) const {
    if (T.isNull())
      return T;
    ASTContext &Ctx = getASTContext();
    while (true) {
      T = Ctx.getCanonicalType(T);
      SplitQualType Split = T.split();
      const Type *Ty = Split.Ty;

      if (const auto *AT = dyn_cast<AutoType>(Ty)) {
        if (AT->isDeduced() && !AT->getDeducedType().isNull()) {
          T = Ctx.getQualifiedType(AT->getDeducedType(), Split.Quals);
          continue;
        }
      } else if (const auto *DTST =
                     dyn_cast<DeducedTemplateSpecializationType>(Ty)) {
        if (DTST->isDeduced() && !DTST->getDeducedType().isNull()) {
          T = Ctx.getQualifiedType(DTST->getDeducedType(), Split.Quals);
          continue;
        }
      } else if (const auto *DT = dyn_cast<DecltypeType>(Ty)) {
        if (!DT->isDependentType() && !DT->getUnderlyingType().isNull()) {
          T = Ctx.getQualifiedType(DT->getUnderlyingType(), Split.Quals);
          continue;
        }
      } else if (const auto *TOT = dyn_cast<TypeOfType>(Ty)) {
        T = Ctx.getQualifiedType(TOT->getUnmodifiedType(), Split.Quals);
        continue;
      } else if (const auto *PIT = dyn_cast<PackIndexingType>(Ty)) {
        if (PIT->hasSelectedType()) {
          T = Ctx.getQualifiedType(PIT->getSelectedType(), Split.Quals);
          continue;
        }
      }
      break;
    }
    return T;
  }

  void mangleType(QualType T) {
    if (T.isNull()) {
      Out << "void";
      return;
    }

    QualType Canon = unwrapTransparentType(T);
    SplitQualType Split = Canon.split();
    Qualifiers Q = Split.Quals;
    const Type *Ty = Split.Ty;

    // 1. Check CVR / address-space qualifiers one layer at a time in canonical
    //    order (`c:` outermost, then `v:`, then `r:`, then `@as`).
    if (Q.hasConst() || Q.hasVolatile() || Q.hasRestrict() ||
        Q.getAddressSpace() != LangAS::Default) {
      if (std::optional<unsigned> Id = findTypeSubst(Canon)) {
        emitBackref(*Id);
        return;
      }

      ASTContext &Ctx = getASTContext();
      if (Q.hasConst()) {
        Q.removeConst();
        Out << "c:";
        mangleType(Ctx.getQualifiedType(Ty, Q));
        registerTypeSubst(Canon);
        return;
      }
      if (Q.hasVolatile()) {
        Q.removeVolatile();
        Out << "v:";
        mangleType(Ctx.getQualifiedType(Ty, Q));
        registerTypeSubst(Canon);
        return;
      }
      if (Q.hasRestrict()) {
        Q.removeRestrict();
        Out << "r:";
        mangleType(Ctx.getQualifiedType(Ty, Q));
        registerTypeSubst(Canon);
        return;
      }
      LangAS AS = Q.getAddressSpace();
      Q.removeAddressSpace();
      Out << "@as(";
      if (isTargetAddressSpace(AS))
        Out << toTargetAddressSpace(AS);
      else
        Out << static_cast<unsigned>(AS);
      Out << ',';
      mangleType(Ctx.getQualifiedType(Ty, Q));
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    // 2. Builtin / primitive types are never registered (§5.3).
    if (const auto *BT = dyn_cast<BuiltinType>(Ty)) {
      mangleBuiltinType(BT);
      return;
    }

    if (const auto *AT = dyn_cast<AutoType>(Ty)) {
      if (!AT->isConstrained()) {
        Out << (AT->isDecltypeAuto() ? "dauto_t" : "auto_t");
        return;
      }
    }

    // 3. Record / Enum types share the DeclSubsts table with scope prefixes so
    //    `std::vector<int>::swap(std::vector<int>&)` compresses to `&#2`.
    if (const auto *TT = dyn_cast<TagType>(Ty)) {
      const TagDecl *TD = TT->getDecl();
      if (std::optional<unsigned> Id = findDeclSubst(TD)) {
        emitBackref(*Id);
        return;
      }
      Out << "t(";
      mangleTypePath(TD);
      Out << ')';
      return;
    }

    // 4. All other non-builtin compound types: check TypeSubsts before
    //    emitting, and register bottom-up upon completion.
    if (std::optional<unsigned> Id = findTypeSubst(Canon)) {
      emitBackref(*Id);
      return;
    }

    switch (Ty->getTypeClass()) {
    case Type::Pointer:
      Out << '*';
      mangleType(cast<PointerType>(Ty)->getPointeeType());
      registerTypeSubst(Canon);
      return;

    case Type::ObjCObjectPointer:
      Out << '*';
      mangleType(cast<ObjCObjectPointerType>(Ty)->getPointeeType());
      registerTypeSubst(Canon);
      return;

    case Type::LValueReference:
      Out << '&';
      mangleType(cast<LValueReferenceType>(Ty)->getPointeeType());
      registerTypeSubst(Canon);
      return;

    case Type::RValueReference:
      Out << "&&";
      mangleType(cast<RValueReferenceType>(Ty)->getPointeeType());
      registerTypeSubst(Canon);
      return;

    case Type::ConstantArray:
    case Type::ArrayParameter: {
      const auto *CAT = cast<ConstantArrayType>(Ty);
      Out << '[';
      mangleAPIntUnsigned(CAT->getSize());
      Out << ']';
      mangleType(CAT->getElementType());
      registerTypeSubst(Canon);
      return;
    }

    case Type::IncompleteArray:
      Out << "[]";
      mangleType(cast<IncompleteArrayType>(Ty)->getElementType());
      registerTypeSubst(Canon);
      return;

    case Type::VariableArray:
      Out << "[?]";
      mangleType(cast<VariableArrayType>(Ty)->getElementType());
      registerTypeSubst(Canon);
      return;

    case Type::DependentSizedArray: {
      const auto *DSAT = cast<DependentSizedArrayType>(Ty);
      Out << "[?";
      mangleExpr(DSAT->getSizeExpr());
      Out << ']';
      mangleType(DSAT->getElementType());
      registerTypeSubst(Canon);
      return;
    }

    case Type::MemberPointer: {
      const auto *MPT = cast<MemberPointerType>(Ty);
      Out << "m(";
      NestedNameSpecifier Qual = MPT->getQualifier();
      if (Qual && Qual.getKind() == NestedNameSpecifier::Kind::Type) {
        mangleType(QualType(Qual.getAsType(), 0));
      } else if (const CXXRecordDecl *RD = MPT->getMostRecentCXXRecordDecl()) {
        mangleType(getASTContext().getCanonicalTagType(RD));
      } else {
        Out << "void";
      }
      Out << ',';
      mangleType(MPT->getPointeeType());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::FunctionProto: {
      const auto *FPT = cast<FunctionProtoType>(Ty);
      Out << "f(";
      mangleParamList(FPT);
      Out << ')';
      mangleMethodQuals(FPT, /*IsExplicitObjectMethod=*/false);
      Out << "->";
      mangleType(FPT->getReturnType());
      registerTypeSubst(Canon);
      return;
    }

    case Type::FunctionNoProto: {
      const auto *FNPT = cast<FunctionNoProtoType>(Ty);
      Out << "f()->";
      mangleType(FNPT->getReturnType());
      registerTypeSubst(Canon);
      return;
    }

    case Type::InjectedClassName: {
      const auto *ICNT = cast<InjectedClassNameType>(Ty);
      const CXXRecordDecl *RD = ICNT->getDecl();
      ArrayRef<TemplateArgument> Args = ICNT->getTemplateArgs(getASTContext());
      Out << "t(";
      mangleTypePath(RD);
      if (!Args.empty()) {
        mangleTemplateArgs(Args);
        // Demangler registers the template-arg specialization at closing `>`.
        registerTypeSubst(Canon);
      } else {
        // Already registered as RD by mangleTypePath; map Canon to RD's ID.
        if (std::optional<unsigned> RDId = findDeclSubst(RD))
          TypeSubsts.try_emplace(Canon.getAsOpaquePtr(), *RDId);
      }
      Out << ')';
      return;
    }

    case Type::TemplateSpecialization: {
      const auto *TST = cast<TemplateSpecializationType>(Ty);
      Out << "@tpltype(";
      mangleTemplateName(TST->getTemplateName());
      mangleTemplateArgs(TST->template_arguments());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::DependentName: {
      const auto *DNT = cast<DependentNameType>(Ty);
      Out << "@dep(";
      mangleNestedNameSpecifierType(DNT->getQualifier());
      Out << ',';
      mangleIdent(DNT->getIdentifier());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::TemplateTypeParm: {
      const auto *TTPT = cast<TemplateTypeParmType>(Ty);
      Out << "@tp(" << TTPT->getDepth() << ',' << TTPT->getIndex() << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::Auto: {
      const auto *AT = cast<AutoType>(Ty);
      Out << "@cauto(";
      if (const TemplateDecl *CD = AT->getTypeConstraintConcept())
        mangleDeclPath(CD);
      else
        Out << "@unnamed(0)";
      if (!AT->getTypeConstraintArguments().empty())
        mangleTemplateArgs(AT->getTypeConstraintArguments());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::DeducedTemplateSpecialization: {
      const auto *DTST = cast<DeducedTemplateSpecializationType>(Ty);
      Out << "@dtpl(";
      mangleTemplateName(DTST->getTemplateName());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::Decltype: {
      const auto *DT = cast<DecltypeType>(Ty);
      Out << "@decltype(";
      mangleExpr(DT->getUnderlyingExpr());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::TypeOfExpr: {
      const auto *TOE = cast<TypeOfExprType>(Ty);
      Out << "@decltype(";
      mangleExpr(TOE->getUnderlyingExpr());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::PackExpansion:
      Out << "@pexp(";
      mangleType(cast<PackExpansionType>(Ty)->getPattern());
      Out << ')';
      registerTypeSubst(Canon);
      return;

    case Type::PackIndexing: {
      const auto *PIT = cast<PackIndexingType>(Ty);
      Out << "@pidx(";
      mangleType(PIT->getPattern());
      Out << ',';
      mangleExpr(PIT->getIndexExpr());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::SubstTemplateTypeParmPack: {
      const auto *SP = cast<SubstTemplateTypeParmPackType>(Ty);
      Out << "@tpack(" << SP->getIndex() << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::SubstBuiltinTemplatePack: {
      const auto *SP = cast<SubstBuiltinTemplatePackType>(Ty);
      Out << "@btpack(";
      mangleTemplateArg(SP->getArgumentPack());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::Vector:
    case Type::ExtVector: {
      const auto *VT = cast<VectorType>(Ty);
      Out << "@vec(" << VT->getNumElements() << ',';
      mangleType(VT->getElementType());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::DependentVector: {
      const auto *DVT = cast<DependentVectorType>(Ty);
      Out << "@dvec(";
      mangleExpr(DVT->getSizeExpr());
      Out << ',';
      mangleType(DVT->getElementType());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::DependentSizedExtVector: {
      const auto *DSEVT = cast<DependentSizedExtVectorType>(Ty);
      Out << "@dvec(";
      mangleExpr(DSEVT->getSizeExpr());
      Out << ',';
      mangleType(DSEVT->getElementType());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::BitInt: {
      const auto *BIT = cast<BitIntType>(Ty);
      Out << (BIT->isUnsigned() ? "@bu(" : "@bi(") << BIT->getNumBits() << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::DependentBitInt: {
      const auto *DBIT = cast<DependentBitIntType>(Ty);
      Out << (DBIT->isUnsigned() ? "@dbu(" : "@dbi(");
      mangleExpr(DBIT->getNumBitsExpr());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::Complex:
      Out << "@cplx(";
      mangleType(cast<ComplexType>(Ty)->getElementType());
      Out << ')';
      registerTypeSubst(Canon);
      return;

    case Type::Atomic:
      Out << "@atom(";
      mangleType(cast<AtomicType>(Ty)->getValueType());
      Out << ')';
      registerTypeSubst(Canon);
      return;

    case Type::BlockPointer:
      Out << "@blk(";
      mangleType(cast<BlockPointerType>(Ty)->getPointeeType());
      Out << ')';
      registerTypeSubst(Canon);
      return;

    case Type::ConstantMatrix: {
      const auto *CMT = cast<ConstantMatrixType>(Ty);
      Out << "@mat(" << CMT->getNumRows() << ',' << CMT->getNumColumns() << ',';
      mangleType(CMT->getElementType());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::DependentSizedMatrix: {
      const auto *DSMT = cast<DependentSizedMatrixType>(Ty);
      Out << "@dmat(";
      mangleExpr(DSMT->getRowExpr());
      Out << ',';
      mangleExpr(DSMT->getColumnExpr());
      Out << ',';
      mangleType(DSMT->getElementType());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::DependentAddressSpace: {
      const auto *DAST = cast<DependentAddressSpaceType>(Ty);
      Out << "@das(";
      mangleExpr(DAST->getAddrSpaceExpr());
      Out << ',';
      mangleType(DAST->getPointeeType());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::UnaryTransform: {
      const auto *UTT = cast<UnaryTransformType>(Ty);
      Out << "@utx(" << static_cast<unsigned>(UTT->getUTTKind()) << ',';
      mangleType(UTT->getBaseType());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::UnresolvedUsing: {
      const auto *UUT = cast<UnresolvedUsingType>(Ty);
      Out << "@using(";
      mangleDeclPath(UUT->getDecl());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::Pipe: {
      const auto *PT = cast<PipeType>(Ty);
      Out << (PT->isReadOnly() ? "@pipe(r," : "@pipe(w,");
      mangleType(PT->getElementType());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::OverflowBehavior: {
      const auto *OBT = cast<OverflowBehaviorType>(Ty);
      Out << (OBT->isWrapKind() ? "@ovf(w," : "@ovf(t,");
      mangleType(OBT->getUnderlyingType());
      Out << ')';
      registerTypeSubst(Canon);
      return;
    }

    case Type::ObjCInterface:
      Out << "@objc(";
      mangleIdent(cast<ObjCInterfaceType>(Ty)->getDecl()->getName());
      Out << ')';
      registerTypeSubst(Canon);
      return;

    case Type::ObjCObject:
      Out << "@objcobj(";
      mangleType(cast<ObjCObjectType>(Ty)->getBaseType());
      Out << ')';
      registerTypeSubst(Canon);
      return;

    case Type::HLSLAttributedResource:
    case Type::HLSLInlineSpirv:
      Out << "@raw(" << static_cast<unsigned>(Ty->getTypeClass()) << ')';
      registerTypeSubst(Canon);
      return;

    // Builtin / Record / Enum / sugar handled above.
    case Type::Builtin:
    case Type::Record:
    case Type::Enum:
    case Type::TypeOf:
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
  // Thunk adjustments (§5.1: `adj := sint [ "@v" sint ]`)
  //===--------------------------------------------------------------------===//

  void mangleThisAdjustment(const ThisAdjustment &Adj) {
    mangleSignedInt(Adj.NonVirtual);
    if (Adj.Virtual.Nocturne.VCallOffset != 0) {
      Out << "@v";
      mangleSignedInt(Adj.Virtual.Nocturne.VCallOffset);
    }
  }

  void mangleReturnAdjustment(const ReturnAdjustment &Adj) {
    mangleSignedInt(Adj.NonVirtual);
    if (Adj.Virtual.Nocturne.VBaseOffset != 0) {
      Out << "@v";
      mangleSignedInt(Adj.Virtual.Nocturne.VBaseOffset);
    }
  }

  void mangleSignedIntPublic(int64_t V) { mangleSignedInt(V); }
  void mangleTypePublic(QualType T) { mangleType(T); }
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
  Out << "N!";
  Mangler.mangleEncoding(GD);
}

void NocturneMangleContextImpl::mangleThunk(const CXXMethodDecl *MD,
                                            const ThunkInfo &Thunk,
                                            bool ElideOverrideInfo,
                                            raw_ostream &Out) {
  // N!thunk:<this-adj>[->ret-adj]:<entity> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!thunk:";
  Mangler.mangleThisAdjustment(Thunk.This);
  if (!Thunk.Return.isEmpty()) {
    Out << "->";
    Mangler.mangleReturnAdjustment(Thunk.Return);
  }
  Out << ':';
  Mangler.mangleEncoding(GlobalDecl(MD));
}

void NocturneMangleContextImpl::mangleCXXDtorThunk(const CXXDestructorDecl *DD,
                                                   CXXDtorType Type,
                                                   const ThunkInfo &Thunk,
                                                   bool ElideOverrideInfo,
                                                   raw_ostream &Out) {
  // N!thunk:<this-adj>[->ret-adj]:<entity> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!thunk:";
  Mangler.mangleThisAdjustment(Thunk.This);
  if (!Thunk.Return.isEmpty()) {
    Out << "->";
    Mangler.mangleReturnAdjustment(Thunk.Return);
  }
  Out << ':';
  Mangler.mangleEncoding(GlobalDecl(DD, Dtor_Unified));
}

void NocturneMangleContextImpl::mangleReferenceTemporary(
    const VarDecl *D, unsigned ManglingNumber, raw_ostream &Out) {
  // N!tmp:<uint>:<decl_path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!tmp:" << ManglingNumber << ':';
  Mangler.mangleDeclPath(D);
}

void NocturneMangleContextImpl::mangleCXXVTable(const CXXRecordDecl *RD,
                                                raw_ostream &Out) {
  // N!vt:<type_path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!vt:";
  Mangler.mangleTypePath(RD);
}

void NocturneMangleContextImpl::mangleCXXCtorVTable(const CXXRecordDecl *RD,
                                                    int64_t Offset,
                                                    const CXXRecordDecl *Type,
                                                    raw_ostream &Out) {
  // N!vc:<derived>@<offset>:<base> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!vc:";
  Mangler.mangleTypePath(RD);
  Out << '@';
  Mangler.mangleSignedIntPublic(Offset);
  Out << ':';
  Mangler.mangleTypePath(Type);
}

void NocturneMangleContextImpl::mangleCXXVTT(const CXXRecordDecl *RD,
                                             raw_ostream &Out) {
  mangleCXXSubVTableArray(RD, Out);
}

void NocturneMangleContextImpl::mangleCXXSubVTableArray(const CXXRecordDecl *RD,
                                                        raw_ostream &Out) {
  // N!subvt:<type_path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!subvt:";
  Mangler.mangleTypePath(RD);
}

void NocturneMangleContextImpl::mangleCXXRTTI(QualType T, raw_ostream &Out) {
  // N!ti:<type> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!ti:";
  Mangler.mangleTypePublic(T);
}

void NocturneMangleContextImpl::mangleCXXRTTIBaseArray(const CXXRecordDecl *RD,
                                                       raw_ostream &Out) {
  // N!tb:<type_path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!tb:";
  Mangler.mangleTypePath(RD);
}

void NocturneMangleContextImpl::mangleCXXRTTIName(QualType T, raw_ostream &Out,
                                                  bool NormalizeIntegers) {
  // N!ts:<type> (§5.1)
  NocturneNameMangler Mangler(*this, Out, NormalizeIntegers);
  Out << "N!ts:";
  Mangler.mangleTypePublic(T);
}

void NocturneMangleContextImpl::mangleCanonicalTypeName(
    QualType T, raw_ostream &Out, bool NormalizeIntegers) {
  // Raw canonical `<type>` string without `N!ts:` prefix.
  NocturneNameMangler Mangler(*this, Out, NormalizeIntegers);
  Mangler.mangleTypePublic(T);
}

void NocturneMangleContextImpl::mangleStringLiteral(const StringLiteral *,
                                                    raw_ostream &) {
  llvm_unreachable("Nocturne ABI does not mangle string literals");
}

void NocturneMangleContextImpl::mangleStaticGuardVariable(const VarDecl *D,
                                                          raw_ostream &Out) {
  // N!gate:<decl_path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!gate:";
  Mangler.mangleDeclPath(D);
}

void NocturneMangleContextImpl::mangleDynamicInitializer(const VarDecl *D,
                                                         raw_ostream &Out) {
  // N!init:<decl_path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!init:";
  Mangler.mangleDeclPath(D);
}

void NocturneMangleContextImpl::mangleDynamicAtExitDestructor(
    const VarDecl *D, raw_ostream &Out) {
  // N!fini:<decl_path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!fini:";
  Mangler.mangleDeclPath(D);
}

void NocturneMangleContextImpl::mangleSEHFilterExpression(
    GlobalDecl EnclosingDecl, raw_ostream &Out) {
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!seh_filter:";
  Mangler.mangleEncoding(EnclosingDecl);
}

void NocturneMangleContextImpl::mangleSEHFinallyBlock(GlobalDecl EnclosingDecl,
                                                     raw_ostream &Out) {
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!seh_finally:";
  Mangler.mangleEncoding(EnclosingDecl);
}

void NocturneMangleContextImpl::mangleThreadLocalInit(const VarDecl *D,
                                                      raw_ostream &Out) {
  // N!tls_init:<decl_path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!tls_init:";
  Mangler.mangleDeclPath(D);
}

void NocturneMangleContextImpl::mangleThreadLocalWrapper(const VarDecl *D,
                                                         raw_ostream &Out) {
  // N!tls_get:<decl_path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!tls_get:";
  Mangler.mangleDeclPath(D);
}

void NocturneMangleContextImpl::mangleLambdaSig(const CXXRecordDecl *Lambda,
                                                raw_ostream &Out) {
  NocturneNameMangler Mangler(*this, Out);
  Mangler.mangleLambdaSignature(Lambda);
}

void NocturneMangleContextImpl::mangleModuleInitializer(const Module *M,
                                                        raw_ostream &Out) {
  // N!mod:<module_name> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!mod:";
  Mangler.mangleModuleName(M);
}

NocturneMangleContext *
NocturneMangleContext::create(ASTContext &Context, DiagnosticsEngine &Diags,
                              bool IsAux) {
  return new NocturneMangleContextImpl(Context, Diags, IsAux);
}
