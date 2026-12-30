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
// Every emitted symbol strictly conforms to the closed BNF in §5.1–§5.2:
// zero raw compiler enum numbers, zero silent collision fallbacks, and a hard
// compile diagnostic on any non-Nocturne / unmangleable AST node.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/Mangle.h"
#include "clang/AST/APValue.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclOpenMP.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/ExprConcepts.h"
#include "clang/AST/NestedNameSpecifier.h"
#include "clang/AST/TemplateBase.h"
#include "clang/AST/TemplateName.h"
#include "clang/AST/Type.h"
#include "clang/Basic/ABI.h"
#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/ExpressionTraits.h"
#include "clang/Basic/Module.h"
#include "clang/Basic/OperatorKinds.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/Basic/Thunk.h"
#include "clang/Basic/TypeTraits.h"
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
#include <string>
#include <utility>

using namespace clang;

namespace {

static const DeclContext *getEffectiveDeclContext(const Decl *D) {
  if (const auto *RD = dyn_cast<CXXRecordDecl>(D)) {
    if (RD->isLambda())
      if (const auto *ContextParam =
              dyn_cast_or_null<ParmVarDecl>(RD->getLambdaContextDecl()))
        if (const DeclContext *ParamDC = ContextParam->getDeclContext())
          return ParamDC->getRedeclContext();
  }

  if (const auto *VD = dyn_cast<VarDecl>(D))
    if (VD->isExternC())
      return D->getASTContext().getTranslationUnitDecl();

  if (const auto *FD = D->getAsFunction()) {
    if (FD->isExternC())
      return D->getASTContext().getTranslationUnitDecl();
    // C++20 [temp.friend]p9: member-like constrained friend functions and
    // function templates are mangled in their enclosing class scope.
    if (FD->isMemberLikeConstrainedFriend())
      return D->getLexicalDeclContext()->getRedeclContext();
  }

  const DeclContext *DC = D->getDeclContext();
  if (isa<CapturedDecl>(DC) || isa<OMPDeclareReductionDecl>(DC) ||
      isa<OMPDeclareMapperDecl>(DC))
    DC = DC->getParent();

  return DC->getRedeclContext();
}

static const DeclContext *getEffectiveParentContext(const DeclContext *DC) {
  if (const auto *RD = dyn_cast<CXXRecordDecl>(DC)) {
    if (RD->isLambda())
      if (const auto *ContextParam =
              dyn_cast_or_null<ParmVarDecl>(RD->getLambdaContextDecl()))
        if (const DeclContext *ParamDC = ContextParam->getDeclContext())
          return ParamDC->getRedeclContext();
  }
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

/// Maps every UnaryOperatorKind to its stable §5.2 `unary_op` word.
static StringRef mapUnaryOp(UnaryOperatorKind Op) {
  switch (Op) {
  case UO_PostInc:   return "postinc";
  case UO_PostDec:   return "postdec";
  case UO_PreInc:    return "preinc";
  case UO_PreDec:    return "predec";
  case UO_AddrOf:    return "addr";
  case UO_Deref:     return "deref";
  case UO_Plus:      return "pos";
  case UO_Minus:     return "neg";
  case UO_Not:       return "bitnot";
  case UO_LNot:      return "not";
  case UO_Real:      return "real";
  case UO_Imag:      return "imag";
  case UO_Extension: return "ext";
  case UO_Coawait:   return "coawait";
  }
  llvm_unreachable("Unhandled UnaryOperatorKind");
}

/// Maps every BinaryOperatorKind to its stable §5.2 `binary_op` word.
static StringRef mapBinaryOp(BinaryOperatorKind Op) {
  switch (Op) {
  case BO_PtrMemD:   return "ptrmem_d";
  case BO_PtrMemI:   return "ptrmem_i";
  case BO_Mul:       return "mul";
  case BO_Div:       return "div";
  case BO_Rem:       return "mod";
  case BO_Add:       return "add";
  case BO_Sub:       return "sub";
  case BO_Shl:       return "shl";
  case BO_Shr:       return "shr";
  case BO_Cmp:       return "cmp";
  case BO_LT:        return "lt";
  case BO_GT:        return "gt";
  case BO_LE:        return "le";
  case BO_GE:        return "ge";
  case BO_EQ:        return "eq";
  case BO_NE:        return "ne";
  case BO_And:       return "bitand";
  case BO_Xor:       return "bitxor";
  case BO_Or:        return "bitor";
  case BO_LAnd:      return "and";
  case BO_LOr:       return "or";
  case BO_Assign:    return "assign";
  case BO_MulAssign: return "mul_eq";
  case BO_DivAssign: return "div_eq";
  case BO_RemAssign: return "mod_eq";
  case BO_AddAssign: return "add_eq";
  case BO_SubAssign: return "sub_eq";
  case BO_ShlAssign: return "shl_eq";
  case BO_ShrAssign: return "shr_eq";
  case BO_AndAssign: return "and_eq";
  case BO_XorAssign: return "xor_eq";
  case BO_OrAssign:  return "or_eq";
  case BO_Comma:     return "comma";
  }
  llvm_unreachable("Unhandled BinaryOperatorKind");
}

/// Maps supported §5.1 `size_trait` kinds to stable words.
static std::optional<StringRef> mapSizeTrait(UnaryExprOrTypeTrait Kind) {
  switch (Kind) {
  case UETT_SizeOf:           return StringRef("sizeof");
  case UETT_AlignOf:          return StringRef("alignof");
  case UETT_PreferredAlignOf: return StringRef("pref_alignof");
  case UETT_DataSizeOf:       return StringRef("datasizeof");
  case UETT_VecStep:          return StringRef("vec_step");
  default:                    return std::nullopt;
  }
}

/// Maps standard C++23 explicit cast nodes to §5.1 `cast_kind` words.
static std::optional<StringRef> mapCastKind(const ExplicitCastExpr *EC) {
  if (isa<CXXStaticCastExpr>(EC))
    return StringRef("static");
  if (isa<CXXConstCastExpr>(EC))
    return StringRef("const");
  if (isa<CXXReinterpretCastExpr>(EC))
    return StringRef("reint");
  if (isa<CXXDynamicCastExpr>(EC))
    return StringRef("dyn");
  if (isa<CStyleCastExpr>(EC))
    return StringRef("c");
  if (isa<CXXFunctionalCastExpr>(EC))
    return StringRef("func");
  return std::nullopt;
}

/// Maps Clang builtin unary transform traits to stable spelling identifiers.
static StringRef mapUnaryTransformTrait(UnaryTransformType::UTTKind Kind) {
  switch (Kind) {
#define TRANSFORM_TYPE_TRAIT_DEF(Enum, Trait)                                  \
  case UnaryTransformType::Enum:                                               \
    return "__" #Trait;
#include "clang/Basic/TransformTypeTraits.def"
  }
  llvm_unreachable("Unhandled UnaryTransformType::UTTKind");
}

static bool isHLSLTypeTrait(TypeTrait Kind) {
  switch (Kind) {
  case BTT_IsScalarizedLayoutCompatible:
  case UTT_IsIntangibleType:
  case UTT_IsTypedResourceElementCompatible:
  case UTT_IsConstantBufferElementCompatible:
    return true;
  default:
    return false;
  }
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
    if (isLambdaRecord(ND) || isa<DecompositionDecl>(ND))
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
  void mangleCFIFunctionType(const FunctionProtoType *FnType, bool Wide,
                             raw_ostream &Out) override;
  void mangleStringLiteral(const StringLiteral *SL, raw_ostream &Out) override;
  void mangleStaticGuardVariable(const VarDecl *D, raw_ostream &Out) override;
  void mangleDynamicInitializer(const VarDecl *D, raw_ostream &Out) override;
  void mangleDynamicAtExitDestructor(const VarDecl *D,
                                     raw_ostream &Out) override;
  void mangleSEHFilterExpression(GlobalDecl EnclosingDecl,
                                 raw_ostream &Out) override;
  void mangleSEHFinallyBlock(GlobalDecl EnclosingDecl,
                             raw_ostream &Out) override;
  void mangleLambdaSig(const CXXRecordDecl *Lambda, raw_ostream &Out) override;
  void mangleModuleInitializer(const Module *M, raw_ostream &Out) override;
};

/// 道を書く所が、一番外の実体の末尾の名前（5.3 の 1 で登録しない名前）を持つか。
enum class PathRole { Outermost, Inner };

/// Core recursive Nocturne LL(1) `N!` name mangler with 0-based `#<k>`
/// back-reference compression synchronized 1:1 with NocturneDemangle.cpp
/// (docs/nocturne-cxx-abi.md §5.1–§5.3).
class NocturneNameMangler {
  NocturneMangleContextImpl &Context;
  raw_ostream &Out;
  bool NormalizeIntegers = false;
  bool PreserveDeducedTypes = false;
  SourceLocation CurrentLoc;

  /// 名前一つの後方参照の表（5.3 の `T = []`）。項は登録の順の番号で、同じ書き方になる物の鍵を持つ。鍵の種類は、
  /// 同じ宣言から別の書き方が出る所（宣言の名前 `3:foo` と関数の中のスコープ `@loc(...)`、ラムダの文脈の名前）を分ける。
  enum class SubstKind : unsigned { Decl, FunctionScope, LambdaContext, Module, Type };
  using SubstKey = std::pair<unsigned, const void *>;
  uint64_t NextSubstId = 0;
  llvm::DenseMap<SubstKey, uint64_t> Substs;

  /// Local parameter bindings active inside nested `RequiresExpr` nodes.
  unsigned RequiresDepth = 0;
  llvm::DenseMap<const ParmVarDecl *, std::pair<unsigned, unsigned>>
      RequiresParams;

  ASTContext &getASTContext() const { return Context.getASTContext(); }

  void reportUnmangleable(SourceLocation Loc, StringRef Kind) {
    DiagnosticsEngine &Diags = Context.getDiags();
    unsigned DiagID = Diags.getCustomDiagID(
        DiagnosticsEngine::Error, "cannot mangle %0 in Nocturne C++ ABI");
    Diags.Report(Loc.isValid() ? Loc : CurrentLoc, DiagID) << Kind;
  }

  //===--------------------------------------------------------------------===//
  // Back-reference table helpers (§5.3)
  //===--------------------------------------------------------------------===//

  static SubstKey declKey(SubstKind Kind, const Decl *D) {
    return {static_cast<unsigned>(Kind), canonicalizeDeclKey(D)};
  }

  static SubstKey typeKey(QualType Canon) {
    return {static_cast<unsigned>(SubstKind::Type), Canon.getAsOpaquePtr()};
  }

  std::optional<uint64_t> findSubst(SubstKey Key) const {
    if (!Key.second)
      return std::nullopt;
    auto It = Substs.find(Key);
    if (It == Substs.end())
      return std::nullopt;
    return It->second;
  }

  /// 項を 1 件登録する。鍵は 0 個以上で、どれも同じ項を指す（鍵の無い項も番号を使う）。
  void registerSubst(ArrayRef<SubstKey> Keys) {
    uint64_t Id = NextSubstId++;
    for (SubstKey Key : Keys)
      if (Key.second)
        Substs.try_emplace(Key, Id);
  }

  std::optional<uint64_t> findTypeSubst(QualType Canon) const {
    if (Canon.isNull())
      return std::nullopt;
    return findSubst(typeKey(Canon));
  }

  /// 基本でない型を出し終えた時の登録（5.3 の 2）。推論の型を含む型は鍵を持たない。
  void registerTypeSubst(QualType Canon) {
    if (Canon.isNull())
      registerSubst({});
    else
      registerSubst({typeKey(Canon)});
  }

  void emitBackref(uint64_t Id) { Out << '#' << Id; }

  //===--------------------------------------------------------------------===//
  // Low-level identifier, string, integer, and IEEE 754 helpers (§5.1)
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

  /// Encodes raw string literal bytes as a quoted, NUL-free, injective `ident`
  /// (`pos_uint ":" <bytes>`). Always >= 2 bytes (`""`), never contains NUL.
  void mangleStringIdent(StringRef Bytes) {
    SmallString<64> Encoded;
    Encoded.push_back('"');
    for (unsigned char C : Bytes) {
      if (C == '\\') {
        Encoded += "\\\\";
      } else if (C == '"') {
        Encoded += "\\\"";
      } else if (C == '\n') {
        Encoded += "\\n";
      } else if (C == '\r') {
        Encoded += "\\r";
      } else if (C == '\t') {
        Encoded += "\\t";
      } else if (C < 0x20 || C == 0x7f) {
        static const char Hex[] = "0123456789abcdef";
        Encoded += "\\x";
        Encoded.push_back(Hex[(C >> 4) & 0xf]);
        Encoded.push_back(Hex[C & 0xf]);
      } else {
        Encoded.push_back(static_cast<char>(C));
      }
    }
    Encoded.push_back('"');
    mangleIdent(Encoded);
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

  /// Emits `hex_u64 [ Sep hex_u64 ]` for IEEE 754 bit patterns (§5.1).
  void mangleAPFloatHex(const llvm::APFloat &Val, char Sep) {
    llvm::APInt Bits = Val.bitcastToAPInt();
    unsigned Width = Bits.getBitWidth();
    if (Width <= 64) {
      Out << llvm::utohexstr(Bits.getZExtValue(), /*LowerCase=*/true);
      return;
    }
    uint64_t Hi = Bits.extractBitsAsZExtValue(Width - 64, 64);
    uint64_t Lo = Bits.extractBitsAsZExtValue(64, 0);
    Out << llvm::utohexstr(Hi, /*LowerCase=*/true) << Sep
        << llvm::utohexstr(Lo, /*LowerCase=*/true);
  }

  //===--------------------------------------------------------------------===//
  // Path segment model for longest-prefix `#<k>` compression (§5.1, §5.3)
  //===--------------------------------------------------------------------===//

  struct PathSegment {
    enum Kind {
      K_Module,        // @mod(<module_name>)
      K_Namespace,     // @anon or <ident>
      K_FunctionScope, // @loc(<entity>)
      K_LocalDisc,     // @disc(<uint>) (local block discriminator inside @loc)
      K_Tag,           // TagDecl (ident / @lam / @unnamed) [+ <tpl_args>]
      K_Decl,          // NamedDecl (ident / special_name / @sb) [+ <tpl_args>]
      K_LambdaCtx,     // Lambda context variable/field/param ident
      K_DepTypeHead,   // @tp(d,i) | @ttp(d,i) | @decltype(expr) [+ <tpl_args>]
      K_DepName,       // Dependent DeclarationName / Identifier [+ <tpl_args>]
    };

    Kind SegKind = K_Decl;

    /// Canonical substitution key for the FULL segment (including any args).
    const Decl *FullDecl = nullptr;
    QualType FullType;

    /// Canonical substitution key for the template head before `<tpl_args>`.
    const Decl *TemplateHeadDecl = nullptr;

    /// 名前を書く宣言（`FullDecl` が無い時。注入されたクラスの名前）。
    const NamedDecl *NameDecl = nullptr;

    /// Module pointer for `K_Module`.
    const Module *Mod = nullptr;

    /// Numeric discriminator for `K_LocalDisc`.
    uint64_t LocalDisc = 0;

    /// Dependent type head payloads for `K_DepTypeHead`.
    enum DepHeadKind { DH_None, DH_TP, DH_TTP, DH_Decltype };
    DepHeadKind HeadKind = DH_None;
    unsigned DepDepth = 0;
    unsigned DepIndex = 0;
    const Expr *DecltypeExpr = nullptr;

    /// Dependent name payloads for `K_DepName`.
    DeclarationName DepDeclName;
    StringRef RawIdent;

    /// Template arguments attached to this segment.
    bool HasExplicitArgs = false;
    SmallVector<TemplateArgument, 4> ExplicitArgs;

    static PathSegment makeModule(const Module *M) {
      PathSegment S;
      S.SegKind = K_Module;
      S.Mod = M;
      return S;
    }

    static PathSegment makeNamespace(const NamespaceDecl *NS) {
      PathSegment S;
      S.SegKind = K_Namespace;
      S.FullDecl = NS;
      return S;
    }

    static PathSegment makeFunctionScope(const FunctionDecl *FD) {
      PathSegment S;
      S.SegKind = K_FunctionScope;
      S.FullDecl = FD;
      return S;
    }

    static PathSegment makeLocalDisc(uint64_t Disc) {
      PathSegment S;
      S.SegKind = K_LocalDisc;
      S.LocalDisc = Disc;
      return S;
    }

    static PathSegment makeTag(const TagDecl *TD) {
      PathSegment S;
      S.SegKind = K_Tag;
      S.FullDecl = TD;
      if (const auto *CTSD = dyn_cast<ClassTemplateSpecializationDecl>(TD)) {
        S.TemplateHeadDecl = CTSD->getSpecializedTemplate();
        S.HasExplicitArgs = true;
        ArrayRef<TemplateArgument> Args = CTSD->getTemplateArgs().asArray();
        S.ExplicitArgs.assign(Args.begin(), Args.end());
      }
      return S;
    }

    static PathSegment makeDecl(const NamedDecl *ND) {
      PathSegment S;
      S.SegKind = K_Decl;
      S.FullDecl = ND;
      if (const auto *CTSD = dyn_cast<ClassTemplateSpecializationDecl>(ND)) {
        S.TemplateHeadDecl = CTSD->getSpecializedTemplate();
        S.HasExplicitArgs = true;
        ArrayRef<TemplateArgument> Args = CTSD->getTemplateArgs().asArray();
        S.ExplicitArgs.assign(Args.begin(), Args.end());
      } else if (const auto *VTSD =
                     dyn_cast<VarTemplateSpecializationDecl>(ND)) {
        S.TemplateHeadDecl = VTSD->getSpecializedTemplate();
        S.HasExplicitArgs = true;
        ArrayRef<TemplateArgument> Args = VTSD->getTemplateArgs().asArray();
        S.ExplicitArgs.assign(Args.begin(), Args.end());
      } else if (const auto *FD = dyn_cast<FunctionDecl>(ND)) {
        if (const TemplateArgumentList *TAL =
                FD->getTemplateSpecializationArgs()) {
          S.TemplateHeadDecl = FD->getPrimaryTemplate();
          S.HasExplicitArgs = true;
          ArrayRef<TemplateArgument> Args = TAL->asArray();
          S.ExplicitArgs.assign(Args.begin(), Args.end());
        }
      }
      return S;
    }

    static PathSegment makeTemplateSpec(const TemplateDecl *TD,
                                        ArrayRef<TemplateArgument> Args,
                                        QualType Canon) {
      PathSegment S;
      S.SegKind = K_Decl;
      S.FullDecl = nullptr;
      S.FullType = Canon;
      S.TemplateHeadDecl = TD;
      S.HasExplicitArgs = true;
      S.ExplicitArgs.assign(Args.begin(), Args.end());
      return S;
    }

    static PathSegment makeInjectedClassName(const CXXRecordDecl *RD,
                                             ArrayRef<TemplateArgument> Args,
                                             QualType Canon) {
      PathSegment S;
      S.SegKind = K_Tag;
      if (Args.empty()) {
        S.FullDecl = RD;
        S.FullType = Canon;
      } else {
        S.FullDecl = nullptr;
        S.FullType = Canon;
        S.NameDecl = RD;
        // テンプレートの名前は、ほかの所と同じクラステンプレートの宣言を鍵にする。
        S.TemplateHeadDecl = RD->getDescribedClassTemplate()
                                 ? static_cast<const Decl *>(
                                       RD->getDescribedClassTemplate())
                                 : RD;
        S.HasExplicitArgs = true;
        S.ExplicitArgs.assign(Args.begin(), Args.end());
      }
      return S;
    }

    static PathSegment makeLambdaCtx(const NamedDecl *ND) {
      PathSegment S;
      S.SegKind = K_LambdaCtx;
      S.FullDecl = ND;
      // 変数テンプレートの特殊化ごとに、別の閉包の型がある。
      if (const auto *VTSD = dyn_cast<VarTemplateSpecializationDecl>(ND)) {
        S.TemplateHeadDecl = VTSD->getSpecializedTemplate();
        S.HasExplicitArgs = true;
        ArrayRef<TemplateArgument> Args = VTSD->getTemplateArgs().asArray();
        S.ExplicitArgs.assign(Args.begin(), Args.end());
      }
      return S;
    }

    static PathSegment makeTPHead(unsigned Depth, unsigned Index,
                                  QualType Canon) {
      PathSegment S;
      S.SegKind = K_DepTypeHead;
      S.HeadKind = DH_TP;
      S.DepDepth = Depth;
      S.DepIndex = Index;
      S.FullType = Canon;
      return S;
    }

    static PathSegment makeTTPHead(const TemplateTemplateParmDecl *TTPD,
                                   bool HasArgs,
                                   ArrayRef<TemplateArgument> Args,
                                   QualType Canon) {
      PathSegment S;
      S.SegKind = K_DepTypeHead;
      S.HeadKind = DH_TTP;
      S.DepDepth = TTPD->getDepth();
      S.DepIndex = TTPD->getIndex();
      S.HasExplicitArgs = HasArgs;
      if (HasArgs) {
        S.TemplateHeadDecl = TTPD;
        S.FullType = Canon;
        S.ExplicitArgs.assign(Args.begin(), Args.end());
      } else {
        S.FullDecl = TTPD;
        S.FullType = Canon;
      }
      return S;
    }

    static PathSegment makeDecltypeHead(const Expr *E, QualType Canon) {
      PathSegment S;
      S.SegKind = K_DepTypeHead;
      S.HeadKind = DH_Decltype;
      S.DecltypeExpr = E;
      S.FullType = Canon;
      return S;
    }

    static PathSegment makeDepName(DeclarationName DN, bool HasArgs,
                                   ArrayRef<TemplateArgument> Args,
                                   QualType Canon = QualType()) {
      PathSegment S;
      S.SegKind = K_DepName;
      S.DepDeclName = DN;
      S.FullType = Canon;
      S.HasExplicitArgs = HasArgs;
      if (HasArgs)
        S.ExplicitArgs.assign(Args.begin(), Args.end());
      return S;
    }

    static PathSegment makeDepRawIdent(StringRef Ident, bool HasArgs,
                                       ArrayRef<TemplateArgument> Args,
                                       QualType Canon = QualType()) {
      PathSegment S;
      S.SegKind = K_DepName;
      S.RawIdent = Ident;
      S.FullType = Canon;
      S.HasExplicitArgs = HasArgs;
      if (HasArgs)
        S.ExplicitArgs.assign(Args.begin(), Args.end());
      return S;
    }
  };

  void appendLocalDiscIfNeeded(const NamedDecl *ND,
                               SmallVectorImpl<PathSegment> &Segs) {
    unsigned Disc = 0;
    if (getEffectiveDeclContext(ND)->isFunctionOrMethod() &&
        Context.getNextDiscriminator(ND, Disc)) {
      Segs.push_back(PathSegment::makeLocalDisc(Disc));
    }
  }

  /// ラムダの閉包の型は、文脈の宣言（名前空間かクラスのスコープの変数、データのメンバー、引数）ごとに番号を数えるので、
  /// その名前を `@lam(...)` の前の接頭辞にする。
  void appendLambdaContext(const CXXRecordDecl *Lambda,
                           SmallVectorImpl<PathSegment> &Segs) {
    const auto *ND = dyn_cast_or_null<NamedDecl>(Lambda->getLambdaContextDecl());
    if (!ND || !ND->getIdentifier())
      return;
    bool NeedCtx = isa<FieldDecl>(ND) || isa<ParmVarDecl>(ND);
    if (const auto *VD = dyn_cast<VarDecl>(ND))
      NeedCtx = NeedCtx || !VD->isLocalVarDecl();
    if (NeedCtx)
      Segs.push_back(PathSegment::makeLambdaCtx(ND));
  }

  /// クラスか列挙の接頭辞（ラムダの文脈、局所の番号、名前）を足す。
  void appendTagSegments(const TagDecl *TD, SmallVectorImpl<PathSegment> &Segs) {
    if (const auto *RD = dyn_cast<CXXRecordDecl>(TD))
      if (RD->isLambda())
        appendLambdaContext(RD, Segs);
    appendLocalDiscIfNeeded(TD, Segs);
    Segs.push_back(PathSegment::makeTag(TD));
  }

  void collectScopeSegments(const DeclContext *DC, const Module *OwningMod,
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
      if (const auto *NS = dyn_cast<NamespaceDecl>(Elem)) {
        Segs.push_back(PathSegment::makeNamespace(NS));
      } else if (const auto *TD = dyn_cast<TagDecl>(Elem)) {
        appendTagSegments(TD, Segs);
      } else if (const auto *FD = dyn_cast<FunctionDecl>(Elem)) {
        Segs.push_back(PathSegment::makeFunctionScope(FD));
      } else if (const auto *BD = dyn_cast<BlockDecl>(Elem)) {
        reportUnmangleable(BD->getLocation(), "block declaration scope");
      } else if (const auto *ND = dyn_cast<NamedDecl>(Elem)) {
        appendLocalDiscIfNeeded(ND, Segs);
        Segs.push_back(PathSegment::makeDecl(ND));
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

  void mangleDeclarationName(DeclarationName Name, SourceLocation Loc,
                             bool IsUnaryOp = false,
                             const NamedDecl *ND = nullptr) {
    switch (Name.getNameKind()) {
    case DeclarationName::Identifier:
      if (const IdentifierInfo *II = Name.getAsIdentifierInfo()) {
        mangleIdent(II);
        return;
      }
      reportUnmangleable(Loc, "unnamed identifier");
      return;

    case DeclarationName::CXXOperatorName:
      mangleOperatorName(Name.getCXXOverloadedOperator(), IsUnaryOp);
      return;

    case DeclarationName::CXXConversionFunctionName: {
      Out << "@conv<";
      QualType ConvTy = Name.getCXXNameType();
      bool SavedPreserve = PreserveDeducedTypes;
      if (const auto *ConvD = dyn_cast_or_null<CXXConversionDecl>(ND)) {
        if (const FunctionTemplateDecl *FTD = ConvD->getPrimaryTemplate()) {
          ConvTy = cast<CXXConversionDecl>(FTD->getTemplatedDecl())
                       ->getConversionType();
          PreserveDeducedTypes = true;
        } else {
          ConvTy = ConvD->getConversionType();
          if (ConvD->getDescribedFunctionTemplate())
            PreserveDeducedTypes = true;
        }
      }
      mangleType(ConvTy);
      PreserveDeducedTypes = SavedPreserve;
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
    case DeclarationName::ObjCMultiArgSelector:
      reportUnmangleable(Loc, "Objective-C selector");
      return;

    case DeclarationName::CXXUsingDirective:
      reportUnmangleable(Loc, "using-directive declaration");
      return;
    }
    llvm_unreachable("Unhandled DeclarationName::NameKind");
  }

  void mangleTagBaseName(const TagDecl *TD) {
    if (const auto *CXXRD = dyn_cast<CXXRecordDecl>(TD)) {
      if (CXXRD->isLambda()) {
        unsigned Num = CXXRD->getLambdaManglingNumber();
        if (!Num) {
          if (!CXXRD->isExternallyVisible())
            Num = Context.getAnonymousStructId(CXXRD);
          else {
            reportUnmangleable(CXXRD->getLocation(),
                               "unnumbered externally visible lambda");
            return;
          }
        }
        Out << "@lam(" << Num << ',';
        mangleLambdaSignature(CXXRD);
        Out << ')';
        return;
      }
    }

    if (const IdentifierInfo *II = TD->getIdentifier()) {
      mangleIdent(II);
      return;
    }
    if (const TypedefNameDecl *TND = TD->getTypedefNameForAnonDecl()) {
      mangleIdent(TND->getIdentifier());
      return;
    }

    if (TD->isExternallyVisible()) {
      unsigned Num = getASTContext().getManglingNumber(TD, Context.isAux());
      if (Num != 0) {
        Out << "@unnamed(" << Num << ')';
        return;
      }
      reportUnmangleable(TD->getLocation(),
                         "unnumbered externally visible unnamed tag");
      return;
    }
    const FunctionDecl *EnclosingFD =
        dyn_cast<FunctionDecl>(getEffectiveDeclContext(TD));
    Out << "@unnamed(" << Context.getAnonymousStructId(TD, EnclosingFD) << ')';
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
      if (DD->bindings().empty()) {
        reportUnmangleable(DD->getLocation(), "empty structured binding");
        return;
      }
      unsigned Num = getASTContext().getManglingNumber(DD, Context.isAux());
      Out << "@sb(" << Num;
      for (const BindingDecl *BD : DD->bindings()) {
        Out << ',';
        if (const IdentifierInfo *II = BD->getIdentifier())
          mangleIdent(II);
        else
          reportUnmangleable(BD->getLocation(),
                             "unnamed binding in structured binding");
      }
      Out << ')';
      return;
    }

    if (const auto *TD = dyn_cast<TagDecl>(ND)) {
      mangleTagBaseName(TD);
      return;
    }

    DeclarationName Name = ND->getDeclName();
    if (Name.getNameKind() == DeclarationName::Identifier &&
        !Name.getAsIdentifierInfo()) {
      // Anonymous union variable: disambiguate by its first named data member.
      if (const auto *VD = dyn_cast<VarDecl>(ND)) {
        if (const RecordDecl *RD = VD->getType()->getAsRecordDecl()) {
          if (RD->isUnion()) {
            if (const FieldDecl *FirstMem = RD->findFirstNamedDataMember()) {
              mangleIdent(FirstMem->getIdentifier());
              return;
            }
          }
        }
      }
      reportUnmangleable(ND->getLocation(), "unnamed non-tag declaration");
      return;
    }

    mangleDeclarationName(Name, ND->getLocation(), isUnaryOperatorDecl(ND), ND);
  }

  /// 接頭辞の全体の鍵（5.3 の 1）。同じ鍵の項は、同じ書き方になる。
  SmallVector<SubstKey, 2> segmentKeys(const PathSegment &Seg) const {
    SmallVector<SubstKey, 2> Keys;
    switch (Seg.SegKind) {
    case PathSegment::K_Module:
      Keys.push_back({static_cast<unsigned>(SubstKind::Module), Seg.Mod});
      return Keys;
    case PathSegment::K_FunctionScope:
      Keys.push_back(declKey(SubstKind::FunctionScope, Seg.FullDecl));
      return Keys;
    case PathSegment::K_LambdaCtx:
      Keys.push_back(declKey(SubstKind::LambdaContext, Seg.FullDecl));
      return Keys;
    case PathSegment::K_LocalDisc:
      return Keys;
    case PathSegment::K_Namespace:
    case PathSegment::K_Tag:
    case PathSegment::K_Decl:
    case PathSegment::K_DepTypeHead:
    case PathSegment::K_DepName:
      if (Seg.FullDecl)
        Keys.push_back(declKey(SubstKind::Decl, Seg.FullDecl));
      if (!Seg.FullType.isNull())
        Keys.push_back(typeKey(Seg.FullType));
      return Keys;
    }
    llvm_unreachable("Unhandled PathSegment::Kind");
  }

  std::optional<uint64_t> findSegment(const PathSegment &Seg) const {
    for (SubstKey Key : segmentKeys(Seg))
      if (std::optional<uint64_t> Id = findSubst(Key))
        return Id;
    return std::nullopt;
  }

  /// テンプレートの名前（`<` の前）の鍵。
  SubstKey templateNameKey(const PathSegment &Seg) const {
    if (!Seg.TemplateHeadDecl)
      return {static_cast<unsigned>(SubstKind::Decl), nullptr};
    return declKey(SubstKind::Decl, Seg.TemplateHeadDecl);
  }

  /// 接頭辞の名前の部分（`<tpl_args>` を除く）を書く。
  void emitSegmentName(const PathSegment &Seg) {
    switch (Seg.SegKind) {
    case PathSegment::K_Module:
      Out << "@mod(";
      mangleModuleName(Seg.Mod);
      Out << ')';
      return;

    case PathSegment::K_Namespace: {
      const auto *NS = cast<NamespaceDecl>(Seg.FullDecl);
      if (NS->isAnonymousNamespace())
        Out << "@anon";
      else
        mangleIdent(NS->getIdentifier());
      return;
    }

    case PathSegment::K_FunctionScope: {
      const auto *FD = cast<FunctionDecl>(Seg.FullDecl);
      Out << "@loc(";
      GlobalDecl EnclosingGD;
      if (const auto *CD = dyn_cast<CXXConstructorDecl>(FD))
        EnclosingGD = GlobalDecl(CD, Ctor_Complete);
      else if (const auto *DD = dyn_cast<CXXDestructorDecl>(FD))
        EnclosingGD = GlobalDecl(DD, Dtor_Unified);
      else
        EnclosingGD = GlobalDecl(FD);
      mangleEncoding(EnclosingGD, PathRole::Inner);
      Out << ')';
      return;
    }

    case PathSegment::K_LocalDisc:
      Out << "@disc(" << Seg.LocalDisc << ')';
      return;

    case PathSegment::K_LambdaCtx:
      mangleIdent(cast<NamedDecl>(Seg.FullDecl)->getIdentifier());
      return;

    case PathSegment::K_Tag:
      mangleTagBaseName(
          cast<TagDecl>(Seg.FullDecl ? Seg.FullDecl : Seg.NameDecl));
      return;

    case PathSegment::K_Decl:
      mangleUnqualifiedName(
          cast<NamedDecl>(Seg.FullDecl ? Seg.FullDecl : Seg.TemplateHeadDecl));
      return;

    case PathSegment::K_DepTypeHead:
      switch (Seg.HeadKind) {
      case PathSegment::DH_TP:
        Out << "@tp(" << Seg.DepDepth << ',' << Seg.DepIndex << ')';
        return;
      case PathSegment::DH_TTP:
        Out << "@ttp(" << Seg.DepDepth << ',' << Seg.DepIndex << ')';
        return;
      case PathSegment::DH_Decltype:
        Out << "@decltype(";
        mangleExpr(Seg.DecltypeExpr);
        Out << ')';
        return;
      case PathSegment::DH_None:
        break;
      }
      llvm_unreachable("Invalid DepHeadKind");

    case PathSegment::K_DepName:
      if (!Seg.RawIdent.empty())
        mangleIdent(Seg.RawIdent);
      else
        mangleDeclarationName(Seg.DepDeclName, CurrentLoc);
      return;
    }
    llvm_unreachable("Unhandled PathSegment::Kind");
  }

  /// 接頭辞を 1 つ書く（5.3 の 1）。`<tpl_args>` が付く時は、`<` の前でテンプレートの名前を登録する。
  /// `RegisterFull` は、`<tpl_args>` まで含めた接頭辞の全体を登録するか。
  void emitSegment(const PathSegment &Seg, bool RegisterFull) {
    emitSegmentName(Seg);
    if (Seg.HasExplicitArgs) {
      registerSubst({templateNameKey(Seg)});
      mangleTemplateArgs(Seg.ExplicitArgs);
    }
    if (RegisterFull)
      registerSubst(segmentKeys(Seg));
  }

  /// `decl_path`・`type_path` を書く。一度出た一番長い接頭辞を `#<k>`（テンプレートの名前なら `#<k><args>`）にし、
  /// 続く接頭辞を左から書いて登録する。一番外の実体の末尾（`PathRole::Outermost` の最後の接頭辞）だけは登録しない。
  void manglePathSegments(ArrayRef<PathSegment> Segs, PathRole Role) {
    if (Segs.empty())
      return;
    const size_t N = Segs.size();
    const size_t Searchable = Role == PathRole::Outermost ? N - 1 : N;

    size_t Start = 0;
    bool EmittedHead = false;
    for (size_t I = Searchable; I > 0; --I) {
      const PathSegment &Seg = Segs[I - 1];
      if (std::optional<uint64_t> Id = findSegment(Seg)) {
        emitBackref(*Id);
        Start = I;
        EmittedHead = true;
        break;
      }
      if (Seg.HasExplicitArgs) {
        if (std::optional<uint64_t> Id = findSubst(templateNameKey(Seg))) {
          // `#<k>` で出したテンプレートの名前は登録し直さず、`<args>` を閉じた接頭辞だけを登録する。
          emitBackref(*Id);
          mangleTemplateArgs(Seg.ExplicitArgs);
          registerSubst(segmentKeys(Seg));
          Start = I;
          EmittedHead = true;
          break;
        }
      }
    }

    for (size_t I = Start; I < N; ++I) {
      if (EmittedHead)
        Out << '.';
      emitSegment(Segs[I], Role == PathRole::Inner || I + 1 < N);
      EmittedHead = true;
    }
  }

  //===--------------------------------------------------------------------===//
  // Dependent type / NestedNameSpecifier -> PathSegment builders
  //===--------------------------------------------------------------------===//

  void collectTemplateNameSegments(TemplateName TN, bool HasArgs,
                                   ArrayRef<TemplateArgument> Args,
                                   QualType Canon,
                                   SmallVectorImpl<PathSegment> &Segs) {
    if (TN.isNull()) {
      reportUnmangleable(CurrentLoc, "null template name");
      return;
    }

    switch (TN.getKind()) {
    case TemplateName::Template:
    case TemplateName::UsingTemplate:
    case TemplateName::DeducedTemplate: {
      const TemplateDecl *TD = TN.getAsTemplateDecl();
      if (!TD) {
        reportUnmangleable(CurrentLoc, "null template declaration");
        return;
      }
      if (const auto *TTPD = dyn_cast<TemplateTemplateParmDecl>(TD)) {
        Segs.push_back(PathSegment::makeTTPHead(TTPD, HasArgs, Args, Canon));
        return;
      }
      collectScopeSegments(getEffectiveDeclContext(TD),
                           TD->getOwningModuleForLinkage(), Segs);
      if (HasArgs) {
        Segs.push_back(PathSegment::makeTemplateSpec(TD, Args, Canon));
      } else {
        PathSegment S = PathSegment::makeDecl(TD);
        S.FullType = Canon;
        Segs.push_back(std::move(S));
      }
      return;
    }
    case TemplateName::QualifiedTemplate:
      collectTemplateNameSegments(
          TN.getAsQualifiedTemplateName()->getUnderlyingTemplate(), HasArgs,
          Args, Canon, Segs);
      return;
    case TemplateName::SubstTemplateTemplateParm:
      collectTemplateNameSegments(
          TN.getAsSubstTemplateTemplateParm()->getReplacement(), HasArgs, Args,
          Canon, Segs);
      return;
    case TemplateName::SubstTemplateTemplateParmPack: {
      const TemplateTemplateParmDecl *TTPD =
          TN.getAsSubstTemplateTemplateParmPack()->getParameterPack();
      Segs.push_back(PathSegment::makeTTPHead(TTPD, HasArgs, Args, Canon));
      return;
    }
    case TemplateName::DependentTemplate: {
      const DependentTemplateName *DTN = TN.getAsDependentTemplateName();
      collectNNSSegments(DTN->getQualifier(), Segs);
      IdentifierOrOverloadedOperator Name = DTN->getName();
      if (const IdentifierInfo *II = Name.getIdentifier()) {
        Segs.push_back(
            PathSegment::makeDepName(DeclarationName(II), HasArgs, Args, Canon));
      } else {
        DeclarationName OpDN =
            getASTContext().DeclarationNames.getCXXOperatorName(
                Name.getOperator());
        Segs.push_back(PathSegment::makeDepName(OpDN, HasArgs, Args, Canon));
      }
      return;
    }
    case TemplateName::OverloadedTemplate: {
      const OverloadedTemplateStorage *OTS = TN.getAsOverloadedTemplate();
      if (OTS->size() > 0) {
        const NamedDecl *First = *OTS->begin();
        collectScopeSegments(getEffectiveDeclContext(First),
                             First->getOwningModuleForLinkage(), Segs);
        if (HasArgs) {
          PathSegment S = PathSegment::makeDecl(First);
          S.FullDecl = nullptr;
          S.FullType = Canon;
          S.TemplateHeadDecl = First;
          S.HasExplicitArgs = true;
          S.ExplicitArgs.assign(Args.begin(), Args.end());
          Segs.push_back(std::move(S));
        } else {
          PathSegment S = PathSegment::makeDecl(First);
          S.FullType = Canon;
          Segs.push_back(std::move(S));
        }
        return;
      }
      reportUnmangleable(CurrentLoc, "empty overloaded template name");
      return;
    }
    case TemplateName::AssumedTemplate:
      reportUnmangleable(CurrentLoc, "assumed template name");
      return;
    }
    llvm_unreachable("Unhandled TemplateName::NameKind");
  }

  void collectTypeAsPathSegments(QualType T,
                                 SmallVectorImpl<PathSegment> &Segs) {
    bool DummyContainsDeduced = false;
    QualType Canon = unwrapTransparentType(T, DummyContainsDeduced);
    const Type *Ty = Canon.getTypePtr();

    if (const auto *ICNT = dyn_cast<InjectedClassNameType>(Ty)) {
      const CXXRecordDecl *RD = ICNT->getDecl();
      collectScopeSegments(getEffectiveDeclContext(RD),
                           RD->getOwningModuleForLinkage(), Segs);
      Segs.push_back(PathSegment::makeInjectedClassName(
          RD, ICNT->getTemplateArgs(getASTContext()), Canon));
      return;
    }
    if (isa<RecordType>(Ty) || isa<EnumType>(Ty)) {
      const TagDecl *TD = cast<TagType>(Ty)->getDecl();
      collectScopeSegments(getEffectiveDeclContext(TD),
                           TD->getOwningModuleForLinkage(), Segs);
      appendTagSegments(TD, Segs);
      return;
    }
    if (const auto *TST = dyn_cast<TemplateSpecializationType>(Ty)) {
      collectTemplateNameSegments(TST->getTemplateName(), /*HasArgs=*/true,
                                  TST->template_arguments(), Canon, Segs);
      return;
    }
    if (const auto *DNT = dyn_cast<DependentNameType>(Ty)) {
      collectNNSSegments(DNT->getQualifier(), Segs);
      Segs.push_back(PathSegment::makeDepName(
          DeclarationName(DNT->getIdentifier()), /*HasArgs=*/false, {}, Canon));
      return;
    }
    if (const auto *UUT = dyn_cast<UnresolvedUsingType>(Ty)) {
      const UnresolvedUsingTypenameDecl *D = UUT->getDecl();
      collectScopeSegments(getEffectiveDeclContext(D),
                           D->getOwningModuleForLinkage(), Segs);
      PathSegment S = PathSegment::makeDecl(D);
      S.FullType = Canon;
      Segs.push_back(std::move(S));
      return;
    }
    if (const auto *DTST = dyn_cast<DeducedTemplateSpecializationType>(Ty)) {
      collectTemplateNameSegments(DTST->getTemplateName(), /*HasArgs=*/false,
                                  {}, Canon, Segs);
      return;
    }
    if (const auto *TTPT = dyn_cast<TemplateTypeParmType>(Ty)) {
      Segs.push_back(
          PathSegment::makeTPHead(TTPT->getDepth(), TTPT->getIndex(), Canon));
      return;
    }
    if (const auto *SP = dyn_cast<SubstTemplateTypeParmPackType>(Ty)) {
      const TemplateTypeParmDecl *TTP = SP->getReplacedParameter();
      Segs.push_back(
          PathSegment::makeTPHead(TTP->getDepth(), TTP->getIndex(), Canon));
      return;
    }
    if (const auto *DT = dyn_cast<DecltypeType>(Ty)) {
      Segs.push_back(
          PathSegment::makeDecltypeHead(DT->getUnderlyingExpr(), Canon));
      return;
    }
    if (const auto *TOE = dyn_cast<TypeOfExprType>(Ty)) {
      Segs.push_back(
          PathSegment::makeDecltypeHead(TOE->getUnderlyingExpr(), Canon));
      return;
    }
    if (const auto *UTT = dyn_cast<UnaryTransformType>(Ty)) {
      TemplateArgument Arg(UTT->getBaseType());
      Segs.push_back(PathSegment::makeDepRawIdent(
          mapUnaryTransformTrait(UTT->getUTTKind()), /*HasArgs=*/true, {Arg},
          Canon));
      return;
    }

    reportUnmangleable(CurrentLoc,
                       "unsupported qualifier type in nested-name-specifier");
  }

  void collectNNSSegments(NestedNameSpecifier NNS,
                          SmallVectorImpl<PathSegment> &Segs) {
    if (!NNS)
      return;
    switch (NNS.getKind()) {
    case NestedNameSpecifier::Kind::Null:
    case NestedNameSpecifier::Kind::Global:
      return;
    case NestedNameSpecifier::Kind::Namespace: {
      auto [NS, Prefix] = NNS.getAsNamespaceAndPrefix();
      collectScopeSegments(NS->getNamespace(), nullptr, Segs);
      return;
    }
    case NestedNameSpecifier::Kind::Type:
      collectTypeAsPathSegments(QualType(NNS.getAsType(), 0), Segs);
      return;
    case NestedNameSpecifier::Kind::MicrosoftSuper:
      if (const CXXRecordDecl *RD = NNS.getAsMicrosoftSuper()) {
        collectTypeAsPathSegments(getASTContext().getCanonicalTagType(RD),
                                  Segs);
        return;
      }
      reportUnmangleable(CurrentLoc, "null __super qualifier");
      return;
    }
    llvm_unreachable("Unhandled NestedNameSpecifier::Kind");
  }

  static SmallVector<TemplateArgument, 4>
  extractTemplateArgs(ArrayRef<TemplateArgumentLoc> ArgLocs) {
    SmallVector<TemplateArgument, 4> Args;
    Args.reserve(ArgLocs.size());
    for (const TemplateArgumentLoc &AL : ArgLocs)
      Args.push_back(AL.getArgument());
    return Args;
  }

  //===--------------------------------------------------------------------===//
  // Requires constraint helpers (§5.1: `@treq(expr)` / `@req(expr)`)
  //===--------------------------------------------------------------------===//

  void mangleConjunction(ArrayRef<const Expr *> Exprs) {
    assert(!Exprs.empty());
    if (Exprs.size() == 1) {
      mangleExpr(Exprs[0]);
      return;
    }
    Out << "@e(bop,and,";
    mangleConjunction(Exprs.drop_back());
    Out << ',';
    mangleExpr(Exprs.back());
    Out << ')';
  }

  /// Emits `@treq(<expr>)` if `TPL` has any template-head constraints
  /// (explicit `requires`-clause and/or constrained template parameters).
  /// Returns true if `@treq(...)` was emitted.
  bool mangleTemplateConstraints(const TemplateParameterList *TPL) {
    if (!TPL || !TPL->hasAssociatedConstraints())
      return false;
    SmallVector<AssociatedConstraint, 4> ACs;
    TPL->getAssociatedConstraints(ACs);
    SmallVector<const Expr *, 4> Exprs;
    for (const AssociatedConstraint &AC : ACs)
      if (AC.ConstraintExpr)
        Exprs.push_back(AC.ConstraintExpr);
    if (Exprs.empty())
      return false;
    Out << "@treq(";
    mangleConjunction(Exprs);
    Out << ')';
    return true;
  }

public:
  NocturneNameMangler(NocturneMangleContextImpl &C, raw_ostream &Out,
                      bool NormalizeIntegers = false)
      : Context(C), Out(Out), NormalizeIntegers(NormalizeIntegers) {}

  void mangleModuleName(const Module *M) {
    if (!M) {
      reportUnmangleable(CurrentLoc, "null C++20 module");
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
      reportUnmangleable(CurrentLoc, "empty C++20 module name");
  }

  /// Mangles `type_path` for a tag (record/enum), registering all prefixes
  /// including the final tag.
  void mangleTypePath(const TagDecl *TD) {
    SourceLocation SavedLoc = CurrentLoc;
    if (TD->getLocation().isValid())
      CurrentLoc = TD->getLocation();

    SmallVector<PathSegment, 8> Segs;
    collectScopeSegments(getEffectiveDeclContext(TD),
                         TD->getOwningModuleForLinkage(), Segs);
    appendTagSegments(TD, Segs);
    manglePathSegments(Segs, PathRole::Inner);

    CurrentLoc = SavedLoc;
  }

  /// Emits `field_ref := ident | "@f(" uint ")"` (§5.1).
  void mangleFieldRef(const FieldDecl *FD) {
    if (const IdentifierInfo *II = FD->getIdentifier())
      mangleIdent(II);
    else
      Out << "@f(" << FD->getFieldIndex() << ')';
  }

  void collectDeclPathSegments(const NamedDecl *ND,
                               SmallVectorImpl<PathSegment> &Segs) {
    if (const auto *USD = dyn_cast<UsingShadowDecl>(ND))
      ND = USD->getUnderlyingDecl();

    collectScopeSegments(getEffectiveDeclContext(ND),
                         ND->getOwningModuleForLinkage(), Segs);

    // For a C++17 deduction guide, qualify with the deduced template so guides
    // for distinct templates in the same scope never collide.
    if (ND->getDeclName().getNameKind() ==
        DeclarationName::CXXDeductionGuideName) {
      if (const TemplateDecl *TD =
              ND->getDeclName().getCXXDeductionGuideTemplate()) {
        Segs.push_back(PathSegment::makeDecl(TD));
      }
    }

    if (const auto *TD = dyn_cast<TagDecl>(ND)) {
      appendTagSegments(TD, Segs);
      return;
    }
    appendLocalDiscIfNeeded(ND, Segs);
    Segs.push_back(PathSegment::makeDecl(ND));
  }

  /// 宣言の `decl_path` を書く。`Role` が `Outermost` なら末尾の名前を登録しない（5.3 の 1）。
  void mangleDeclPath(const NamedDecl *ND, PathRole Role) {
    if (const auto *USD = dyn_cast<UsingShadowDecl>(ND))
      ND = USD->getUnderlyingDecl();

    SourceLocation SavedLoc = CurrentLoc;
    if (ND->getLocation().isValid())
      CurrentLoc = ND->getLocation();

    SmallVector<PathSegment, 8> Segs;
    collectDeclPathSegments(ND, Segs);
    manglePathSegments(Segs, Role);

    CurrentLoc = SavedLoc;
  }

  /// `decl_path [ tpl_args ]`（コンセプトの名前と引数）を書く。`tpl_args` は末尾の接頭辞の引数になる（5.1 の path_seg）。
  void mangleTemplateIdPath(const TemplateDecl *TD,
                            ArrayRef<TemplateArgument> Args) {
    SourceLocation SavedLoc = CurrentLoc;
    if (TD->getLocation().isValid())
      CurrentLoc = TD->getLocation();

    SmallVector<PathSegment, 8> Segs;
    collectDeclPathSegments(TD, Segs);
    if (!Args.empty()) {
      PathSegment &Last = Segs.back();
      Last.FullDecl = nullptr;
      Last.TemplateHeadDecl = TD;
      Last.HasExplicitArgs = true;
      Last.ExplicitArgs.assign(Args.begin(), Args.end());
    }
    manglePathSegments(Segs, PathRole::Inner);

    CurrentLoc = SavedLoc;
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

  /// 引数の型は、関数の型の一部としての型（配列と関数はポインター、上の段の修飾を除く：[dcl.fct]）で書く。
  void mangleParamList(const FunctionProtoType *FPT) {
    bool First = true;
    for (QualType ParamTy : FPT->param_types()) {
      if (!First)
        Out << ',';
      First = false;
      mangleType(getASTContext().getSignatureParameterType(ParamTy));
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

  /// Mangles `[ treq "," ] sig` for `@lam(<uint>,[treq,]<sig>)` (§5.1).
  void mangleLambdaSignature(const CXXRecordDecl *Lambda) {
    SourceLocation SavedLoc = CurrentLoc;
    if (Lambda->getLocation().isValid())
      CurrentLoc = Lambda->getLocation();

    bool SavedPreserve = PreserveDeducedTypes;
    if (const TemplateParameterList *TPL =
            Lambda->getGenericLambdaTemplateParameterList()) {
      PreserveDeducedTypes = true;
      if (mangleTemplateConstraints(TPL))
        Out << ',';
    }

    const CXXMethodDecl *CallOp = Lambda->getLambdaCallOperator();
    if (!CallOp) {
      Out << "()";
      PreserveDeducedTypes = SavedPreserve;
      CurrentLoc = SavedLoc;
      return;
    }
    const auto *FPT = CallOp->getType()->getAs<FunctionProtoType>();
    mangleSignature(FPT, CallOp->isExplicitObjectMemberFunction(),
                    /*IncludeReturn=*/false);
    PreserveDeducedTypes = SavedPreserve;
    CurrentLoc = SavedLoc;
  }

  /// Mangles `entity := decl_path [ treq ] [ sig ] [ req ]` (`@dtor` has no
  /// `sig`).
  void mangleEncoding(GlobalDecl GD, PathRole Role) {
    const auto *ND = cast<NamedDecl>(GD.getDecl());
    SourceLocation SavedLoc = CurrentLoc;
    if (ND->getLocation().isValid())
      CurrentLoc = ND->getLocation();

    mangleDeclPath(ND, Role);

    if (const auto *FD = dyn_cast<FunctionDecl>(ND)) {
      const FunctionTemplateDecl *PrimaryFTD = FD->getPrimaryTemplate();
      const FunctionTemplateDecl *FTD =
          PrimaryFTD ? PrimaryFTD : FD->getDescribedFunctionTemplate();

      // 1. Template-head requires constraints (`@treq(...)`), before `sig`.
      if (FTD) {
        bool SavedPreserve = PreserveDeducedTypes;
        PreserveDeducedTypes = true;
        mangleTemplateConstraints(FTD->getTemplateParameters());
        PreserveDeducedTypes = SavedPreserve;
      }

      // §5.1: For a function template specialization, take the signature (and
      // trailing requires clause) from the original template declaration so
      // distinct templates instantiating to identical concrete types never
      // collide.
      const FunctionDecl *SigDecl =
          PrimaryFTD ? PrimaryFTD->getTemplatedDecl() : FD;

      // 2. Signature (`sig`); unified destructor (`@dtor`) has no `sig`.
      if (!isa<CXXDestructorDecl>(FD)) {
        bool SavedPreserve = PreserveDeducedTypes;
        if (FTD != nullptr)
          PreserveDeducedTypes = true;

        const auto *FT = SigDecl->getType()->getAs<FunctionType>();
        bool IsTemplateSpec = (FTD != nullptr) ||
                              (FD->getTemplateSpecializationArgs() != nullptr);
        bool IsSpecialReturn =
            isa<CXXConstructorDecl>(SigDecl) || isa<CXXConversionDecl>(SigDecl);
        bool IncludeReturn =
            IsTemplateSpec && !IsSpecialReturn && FT != nullptr;

        bool IsExplicitObj = false;
        if (const auto *MD = dyn_cast<CXXMethodDecl>(SigDecl))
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

        PreserveDeducedTypes = SavedPreserve;
      }

      // 3. Trailing requires clause (`@req(...)`), after `sig`.
      const Expr *Req = SigDecl->getTrailingRequiresClause().ConstraintExpr;
      if (!Req && SigDecl != FD)
        Req = FD->getTrailingRequiresClause().ConstraintExpr;
      if (Req) {
        bool SavedPreserve = PreserveDeducedTypes;
        if (FTD != nullptr)
          PreserveDeducedTypes = true;
        Out << "@req(";
        mangleExpr(Req);
        Out << ')';
        PreserveDeducedTypes = SavedPreserve;
      }
    }

    CurrentLoc = SavedLoc;
  }

  //===--------------------------------------------------------------------===//
  // Template arguments, APValue literals, and expressions (§5.1)
  //===--------------------------------------------------------------------===//

  void mangleTemplateTemplateArg(TemplateName TN) {
    if (TN.isNull()) {
      reportUnmangleable(CurrentLoc, "null template template argument");
      return;
    }

    switch (TN.getKind()) {
    case TemplateName::Template:
    case TemplateName::UsingTemplate:
    case TemplateName::DeducedTemplate: {
      const TemplateDecl *TD = TN.getAsTemplateDecl();
      if (!TD) {
        reportUnmangleable(CurrentLoc, "null template declaration");
        return;
      }
      if (const auto *TTPD = dyn_cast<TemplateTemplateParmDecl>(TD)) {
        Out << "@ttp(" << TTPD->getDepth() << ',' << TTPD->getIndex() << ')';
        return;
      }
      Out << "@tmpl(";
      mangleDeclPath(TD, PathRole::Inner);
      Out << ')';
      return;
    }
    case TemplateName::QualifiedTemplate:
      mangleTemplateTemplateArg(
          TN.getAsQualifiedTemplateName()->getUnderlyingTemplate());
      return;
    case TemplateName::SubstTemplateTemplateParm:
      mangleTemplateTemplateArg(
          TN.getAsSubstTemplateTemplateParm()->getReplacement());
      return;
    case TemplateName::SubstTemplateTemplateParmPack: {
      const TemplateTemplateParmDecl *TTPD =
          TN.getAsSubstTemplateTemplateParmPack()->getParameterPack();
      Out << "@ttp(" << TTPD->getDepth() << ',' << TTPD->getIndex() << ')';
      return;
    }
    case TemplateName::DependentTemplate: {
      const DependentTemplateName *DTN = TN.getAsDependentTemplateName();
      SmallVector<PathSegment, 8> Segs;
      collectNNSSegments(DTN->getQualifier(), Segs);
      IdentifierOrOverloadedOperator Name = DTN->getName();
      if (const IdentifierInfo *II = Name.getIdentifier()) {
        Segs.push_back(
            PathSegment::makeDepName(DeclarationName(II), false, {}));
      } else {
        DeclarationName OpDN =
            getASTContext().DeclarationNames.getCXXOperatorName(
                Name.getOperator());
        Segs.push_back(PathSegment::makeDepName(OpDN, false, {}));
      }
      Out << "@tmpl(";
      manglePathSegments(Segs, PathRole::Inner);
      Out << ')';
      return;
    }
    case TemplateName::OverloadedTemplate: {
      const OverloadedTemplateStorage *OTS = TN.getAsOverloadedTemplate();
      if (OTS->size() > 0) {
        Out << "@tmpl(";
        mangleDeclPath(*OTS->begin(), PathRole::Inner);
        Out << ')';
        return;
      }
      reportUnmangleable(CurrentLoc, "empty overloaded template argument");
      return;
    }
    case TemplateName::AssumedTemplate:
      reportUnmangleable(CurrentLoc, "assumed template argument");
      return;
    }
    llvm_unreachable("Unhandled TemplateName::NameKind");
  }

  void mangleAPValue(const APValue &Val, QualType Ty) {
    switch (Val.getKind()) {
    case APValue::Int:
      if (!Ty.isNull() && Ty->isBooleanType())
        Out << (Val.getInt().getBoolValue() ? "true" : "false");
      else
        mangleAPSInt(Val.getInt());
      return;

    case APValue::Float:
      Out << "f:";
      mangleAPFloatHex(Val.getFloat(), ':');
      return;

    case APValue::ComplexInt:
      Out << "cpx(";
      mangleAPSInt(Val.getComplexIntReal());
      Out << ',';
      mangleAPSInt(Val.getComplexIntImag());
      Out << ')';
      return;

    case APValue::ComplexFloat:
      Out << "cpx(f:";
      mangleAPFloatHex(Val.getComplexFloatReal(), ':');
      Out << ",f:";
      mangleAPFloatHex(Val.getComplexFloatImag(), ':');
      Out << ')';
      return;

    case APValue::LValue: {
      if (Val.isNullPointer()) {
        Out << "null";
        return;
      }
      APValue::LValueBase Base = Val.getLValueBase();
      if (Base.isNull()) {
        if (Val.getLValueOffset().isZero()) {
          Out << "null";
          return;
        }
        reportUnmangleable(CurrentLoc,
                           "null-based LValue with non-zero offset");
        return;
      }

      if (Base.is<DynamicAllocLValue>()) {
        reportUnmangleable(CurrentLoc,
                           "dynamic allocation LValue template argument");
        return;
      }

      size_t PathIdx = 0;
      QualType CurTy = Base.getType().getNonReferenceType();
      ArrayRef<APValue::LValuePathEntry> Path =
          Val.hasLValuePath() ? Val.getLValuePath()
                              : ArrayRef<APValue::LValuePathEntry>();

      if (const auto *VD = Base.dyn_cast<const ValueDecl *>()) {
        if (const auto *TPOD = dyn_cast<TemplateParamObjectDecl>(VD)) {
          Out << "ref:@val(";
          mangleType(TPOD->getType());
          Out << ',';
          mangleAPValue(TPOD->getValue(), TPOD->getType());
          Out << ')';
        } else {
          // Leading named field segments `.ident` immediately following a
          // `decl_path` base share lexical form with `decl_path` segments, so
          // append them into the `PathSegment` sequence to keep `#<k>` prefix
          // registration 1:1 synchronized with NocturneDemangle.cpp (§5.1, §5.3).
          SmallVector<PathSegment, 8> Segs;
          collectDeclPathSegments(VD, Segs);
          while (PathIdx < Path.size() && !CurTy.isNull() &&
                 CurTy->isRecordType()) {
            APValue::BaseOrMemberType BOM = Path[PathIdx].getAsBaseOrMember();
            const auto *FD = dyn_cast<FieldDecl>(BOM.getPointer());
            if (!FD || !FD->getIdentifier())
              break;
            Segs.push_back(PathSegment::makeDepRawIdent(
                FD->getIdentifier()->getName(), /*HasArgs=*/false, {}));
            CurTy = FD->getType().getNonReferenceType();
            ++PathIdx;
          }
          Out << "ref:";
          manglePathSegments(Segs, PathRole::Inner);
        }
      } else if (TypeInfoLValue TI = Base.dyn_cast<TypeInfoLValue>()) {
        Out << "ref:@tinfo(";
        mangleType(QualType(TI.getType(), 0));
        Out << ')';
      } else if (const auto *E = Base.dyn_cast<const Expr *>()) {
        const Expr *Inner = E->IgnoreParens();
        if (const auto *SL = dyn_cast<StringLiteral>(Inner)) {
          Out << "ref:@s:";
          mangleStringIdent(SL->getBytes());
        } else if (const auto *TE = dyn_cast<CXXTypeidExpr>(Inner)) {
          Out << "ref:@tinfo(";
          if (TE->isTypeOperand())
            mangleType(TE->getTypeOperand(getASTContext()));
          else
            mangleType(TE->getExprOperand()->getType());
          Out << ')';
        } else {
          reportUnmangleable(CurrentLoc,
                             "unsupported LValue base expression");
          return;
        }
      } else {
        reportUnmangleable(CurrentLoc, "unsupported LValue template argument");
        return;
      }

      if (Val.hasLValuePath()) {
        for (; PathIdx < Path.size(); ++PathIdx) {
          const APValue::LValuePathEntry &Entry = Path[PathIdx];
          if (!CurTy.isNull() && CurTy->isRecordType()) {
            APValue::BaseOrMemberType BOM = Entry.getAsBaseOrMember();
            if (const auto *FD = dyn_cast<FieldDecl>(BOM.getPointer())) {
              Out << '.';
              mangleFieldRef(FD);
              CurTy = FD->getType().getNonReferenceType();
            } else {
              const auto *BaseRD = cast<CXXRecordDecl>(BOM.getPointer());
              Out << (BOM.getInt() ? ".@vbase(" : ".@base(");
              mangleTypePath(BaseRD);
              Out << ')';
              CurTy = getASTContext().getCanonicalTagType(BaseRD);
            }
          } else if (!CurTy.isNull() && CurTy->isAnyComplexType()) {
            Out << '[' << Entry.getAsArrayIndex() << ']';
            CurTy = CurTy->castAs<ComplexType>()->getElementType();
          } else if (!CurTy.isNull() && CurTy->isArrayType()) {
            Out << '[' << Entry.getAsArrayIndex() << ']';
            CurTy = getASTContext().getAsArrayType(CurTy)->getElementType();
          } else if (!CurTy.isNull() && CurTy->isVectorType()) {
            Out << '[' << Entry.getAsArrayIndex() << ']';
            CurTy = CurTy->castAs<VectorType>()->getElementType();
          } else {
            Out << '[' << Entry.getAsArrayIndex() << ']';
            CurTy = QualType();
          }
        }
      } else if (!Val.getLValueOffset().isZero()) {
        Out << "+off(";
        mangleSignedInt(Val.getLValueOffset().getQuantity());
        Out << ')';
      }

      if (Val.isLValueOnePastTheEnd())
        Out << "@end";
      return;
    }

    case APValue::MemberPointer: {
      Out << "mptr:";
      if (const ValueDecl *D = Val.getMemberPointerDecl()) {
        mangleDeclPath(D, PathRole::Inner);
        ArrayRef<const CXXRecordDecl *> Path = Val.getMemberPointerPath();
        if (!Path.empty()) {
          Out << "@path("
              << (Val.isMemberPointerToDerivedMember() ? '+' : '-');
          for (size_t I = 0; I < Path.size(); ++I) {
            if (I)
              Out << ',';
            mangleTypePath(Path[I]);
          }
          Out << ')';
        }
      } else {
        Out << "null";
      }
      return;
    }

    case APValue::Array: {
      unsigned Total = Val.getArraySize();
      unsigned Init = Val.getArrayInitializedElts();
      QualType ElemTy =
          (!Ty.isNull() && Ty->isArrayType())
              ? Ty->castAsArrayTypeUnsafe()->getElementType()
              : QualType();
      Out << "arr(" << Total;
      for (unsigned I = 0; I < Init; ++I) {
        Out << ',';
        mangleAPValue(Val.getArrayInitializedElt(I), ElemTy);
      }
      if (Val.hasArrayFiller()) {
        Out << ",fill:";
        mangleAPValue(Val.getArrayFiller(), ElemTy);
      }
      Out << ')';
      return;
    }

    case APValue::Struct: {
      Out << "rec(";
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
      Out << ')';
      return;
    }

    case APValue::Union: {
      Out << "uni(";
      if (const FieldDecl *FD = Val.getUnionField()) {
        mangleFieldRef(FD);
        Out << ',';
        mangleAPValue(Val.getUnionValue(), FD->getType());
      } else {
        Out << "none";
      }
      Out << ')';
      return;
    }

    case APValue::Vector: {
      unsigned N = Val.getVectorLength();
      QualType ElemTy = (!Ty.isNull() && Ty->isVectorType())
                            ? Ty->castAs<VectorType>()->getElementType()
                            : QualType();
      Out << "vec(";
      for (unsigned I = 0; I < N; ++I) {
        if (I)
          Out << ',';
        mangleAPValue(Val.getVectorElt(I), ElemTy);
      }
      Out << ')';
      return;
    }

    case APValue::None:
    case APValue::Indeterminate:
    case APValue::FixedPoint:
    case APValue::Matrix:
    case APValue::AddrLabelDiff:
      reportUnmangleable(CurrentLoc, "unsupported APValue template argument");
      return;
    }
    llvm_unreachable("Unhandled APValue::ValueKind");
  }

  /// Mangles `expr := "@e(" expr_body ")"` strictly per §5.1.
  void mangleExpr(const Expr *E) {
    if (!E) {
      Out << "@e(null)";
      return;
    }

    SourceLocation SavedLoc = CurrentLoc;
    if (E->getBeginLoc().isValid())
      CurrentLoc = E->getBeginLoc();

    // Unwrap transparent sugar / implicit conversion wrappers.
    while (E) {
      E = E->IgnoreParens();
      if (const auto *CE = dyn_cast<ConstantExpr>(E)) {
        E = CE->getSubExpr();
      } else if (const auto *EWC = dyn_cast<ExprWithCleanups>(E)) {
        E = EWC->getSubExpr();
      } else if (const auto *ICE = dyn_cast<ImplicitCastExpr>(E)) {
        E = ICE->getSubExpr();
      } else if (const auto *MTE = dyn_cast<MaterializeTemporaryExpr>(E)) {
        E = MTE->getSubExpr();
      } else if (const auto *BTE = dyn_cast<CXXBindTemporaryExpr>(E)) {
        E = BTE->getSubExpr();
      } else if (const auto *SNTTPE = dyn_cast<SubstNonTypeTemplateParmExpr>(E)) {
        E = SNTTPE->getReplacement();
      } else if (const auto *SILE = dyn_cast<CXXStdInitializerListExpr>(E)) {
        E = SILE->getSubExpr();
      } else if (const auto *DAE = dyn_cast<CXXDefaultArgExpr>(E)) {
        E = DAE->getExpr();
      } else if (const auto *DIE = dyn_cast<CXXDefaultInitExpr>(E)) {
        E = DIE->getExpr();
      } else if (const auto *OVE = dyn_cast<OpaqueValueExpr>(E)) {
        if (const Expr *Src = OVE->getSourceExpr())
          E = Src;
        else
          break;
      } else if (const auto *ChE = dyn_cast<ChooseExpr>(E)) {
        if (!ChE->isConditionDependent())
          E = ChE->getChosenSubExpr();
        else
          break;
      } else if (const auto *GSE = dyn_cast<GenericSelectionExpr>(E)) {
        if (!GSE->isResultDependent())
          E = GSE->getResultExpr();
        else
          break;
      } else if (const auto *PIE = dyn_cast<PackIndexingExpr>(E)) {
        if (!PIE->isInstantiationDependent() && PIE->getSelectedIndex())
          E = PIE->getSelectedExpr();
        else
          break;
      } else {
        break;
      }
    }

    if (!E) {
      Out << "@e(null)";
      CurrentLoc = SavedLoc;
      return;
    }

    if (isa<CXXNullPtrLiteralExpr>(E)) {
      Out << "@e(null)";
      CurrentLoc = SavedLoc;
      return;
    }

    if (isa<CXXThisExpr>(E)) {
      Out << "@e(this)";
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *BL = dyn_cast<CXXBoolLiteralExpr>(E)) {
      Out << (BL->getValue() ? "@e(bool,true)" : "@e(bool,false)");
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *IL = dyn_cast<IntegerLiteral>(E)) {
      Out << "@e(int,";
      mangleType(IL->getType());
      Out << ',';
      llvm::APSInt Val(IL->getValue(), IL->getType()->isUnsignedIntegerType());
      mangleAPSInt(Val);
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *CL = dyn_cast<CharacterLiteral>(E)) {
      Out << "@e(int,";
      mangleType(CL->getType());
      Out << ',' << CL->getValue() << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *FL = dyn_cast<FloatingLiteral>(E)) {
      Out << "@e(flt,";
      mangleType(FL->getType());
      Out << ',';
      mangleAPFloatHex(FL->getValue(), ',');
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *SL = dyn_cast<StringLiteral>(E)) {
      Out << "@e(str,";
      mangleStringIdent(SL->getBytes());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *DRE = dyn_cast<DeclRefExpr>(E)) {
      const ValueDecl *D = DRE->getDecl();
      if (const auto *NTTP = dyn_cast<NonTypeTemplateParmDecl>(D)) {
        Out << "@e(nttp," << NTTP->getDepth() << ',' << NTTP->getIndex() << ')';
        CurrentLoc = SavedLoc;
        return;
      }
      if (const auto *PVD = dyn_cast<ParmVarDecl>(D)) {
        auto It = RequiresParams.find(PVD);
        if (It != RequiresParams.end()) {
          Out << "@e(rparm," << It->second.first << ',' << It->second.second
              << ')';
        } else {
          Out << "@e(parm," << PVD->getFunctionScopeDepth() << ','
              << PVD->getFunctionScopeIndex() << ')';
        }
        CurrentLoc = SavedLoc;
        return;
      }
      Out << "@e(ref,";
      if (const auto *FD = dyn_cast<FunctionDecl>(D)) {
        if (const auto *CD = dyn_cast<CXXConstructorDecl>(FD))
          mangleEncoding(GlobalDecl(CD, Ctor_Complete), PathRole::Inner);
        else if (const auto *DD = dyn_cast<CXXDestructorDecl>(FD))
          mangleEncoding(GlobalDecl(DD, Dtor_Unified), PathRole::Inner);
        else
          mangleEncoding(GlobalDecl(FD), PathRole::Inner);
      } else {
        mangleDeclPath(D, PathRole::Inner);
      }
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *SNTTPP = dyn_cast<SubstNonTypeTemplateParmPackExpr>(E)) {
      const NonTypeTemplateParmDecl *NTTP = SNTTPP->getParameterPack();
      Out << "@e(nttppack," << NTTP->getDepth() << ',' << NTTP->getIndex()
          << ',';
      mangleTemplateArg(SNTTPP->getArgumentPack());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *FPP = dyn_cast<FunctionParmPackExpr>(E)) {
      if (const auto *PVD = dyn_cast<ParmVarDecl>(FPP->getParameterPack())) {
        Out << "@e(fpack," << PVD->getFunctionScopeDepth() << ','
            << PVD->getFunctionScopeIndex() << ')';
      } else {
        reportUnmangleable(FPP->getBeginLoc(),
                           "non-parameter pack in FunctionParmPackExpr");
      }
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *PIE = dyn_cast<PackIndexingExpr>(E)) {
      Out << "@e(packidx,";
      mangleExpr(PIE->getPackIdExpression());
      Out << ',';
      mangleExpr(PIE->getIndexExpr());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *UO = dyn_cast<UnaryOperator>(E)) {
      Out << "@e(uop," << mapUnaryOp(UO->getOpcode()) << ',';
      mangleExpr(UO->getSubExpr());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *CA = dyn_cast<CoawaitExpr>(E)) {
      Out << "@e(coawait,";
      mangleExpr(CA->getOperand());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *DCA = dyn_cast<DependentCoawaitExpr>(E)) {
      Out << "@e(coawait,";
      mangleExpr(DCA->getOperand());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *CY = dyn_cast<CoyieldExpr>(E)) {
      Out << "@e(coyield,";
      mangleExpr(CY->getOperand());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *BO = dyn_cast<BinaryOperator>(E)) {
      Out << "@e(bop," << mapBinaryOp(BO->getOpcode()) << ',';
      mangleExpr(BO->getLHS());
      Out << ',';
      mangleExpr(BO->getRHS());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *RBO = dyn_cast<CXXRewrittenBinaryOperator>(E)) {
      CXXRewrittenBinaryOperator::DecomposedForm DF = RBO->getDecomposedForm();
      Out << "@e(bop," << mapBinaryOp(DF.Opcode) << ',';
      mangleExpr(DF.LHS);
      Out << ',';
      mangleExpr(DF.RHS);
      Out << ')';
      CurrentLoc = SavedLoc;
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
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *ChE = dyn_cast<ChooseExpr>(E)) {
      Out << "@e(cond,";
      mangleExpr(ChE->getCond());
      Out << ',';
      mangleExpr(ChE->getLHS());
      Out << ',';
      mangleExpr(ChE->getRHS());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (isa<CUDAKernelCallExpr>(E)) {
      reportUnmangleable(E->getBeginLoc(), "CUDA kernel call expression");
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *CE = dyn_cast<CallExpr>(E)) {
      // Covers CallExpr, CXXOperatorCallExpr, CXXMemberCallExpr, and
      // UserDefinedLiteral.
      Out << "@e(call,";
      mangleExpr(CE->getCallee());
      for (const Expr *Arg : CE->arguments()) {
        Out << ',';
        mangleExpr(Arg);
      }
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *ASE = dyn_cast<ArraySubscriptExpr>(E)) {
      Out << "@e(idx,";
      mangleExpr(ASE->getLHS());
      Out << ',';
      mangleExpr(ASE->getRHS());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *EC = dyn_cast<ExplicitCastExpr>(E)) {
      std::optional<StringRef> CK = mapCastKind(EC);
      if (!CK) {
        reportUnmangleable(EC->getBeginLoc(), "unsupported explicit cast");
        CurrentLoc = SavedLoc;
        return;
      }
      Out << "@e(cast," << *CK << ',';
      mangleType(EC->getTypeAsWritten());
      Out << ',';
      mangleExpr(EC->getSubExpr());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *UETT = dyn_cast<UnaryExprOrTypeTraitExpr>(E)) {
      std::optional<StringRef> TK = mapSizeTrait(UETT->getKind());
      if (!TK) {
        reportUnmangleable(UETT->getBeginLoc(),
                           "unsupported unary expression or type trait");
        CurrentLoc = SavedLoc;
        return;
      }
      Out << "@e(trait," << *TK << ',';
      if (UETT->isArgumentType())
        mangleType(UETT->getArgumentType());
      else
        mangleExpr(UETT->getArgumentExpr());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *SOPE = dyn_cast<SizeOfPackExpr>(E)) {
      const NamedDecl *Pack = SOPE->getPack();
      if (const auto *TTP = dyn_cast_or_null<TemplateTypeParmDecl>(Pack)) {
        Out << "@e(packlen," << TTP->getDepth() << ',' << TTP->getIndex()
            << ')';
      } else if (const auto *NTTP =
                     dyn_cast_or_null<NonTypeTemplateParmDecl>(Pack)) {
        Out << "@e(packlen," << NTTP->getDepth() << ',' << NTTP->getIndex()
            << ')';
      } else if (const auto *TTTP =
                     dyn_cast_or_null<TemplateTemplateParmDecl>(Pack)) {
        Out << "@e(packlen," << TTTP->getDepth() << ',' << TTTP->getIndex()
            << ')';
      } else if (const auto *PVD = dyn_cast_or_null<ParmVarDecl>(Pack)) {
        Out << "@e(packlen," << PVD->getFunctionScopeDepth() << ','
            << PVD->getFunctionScopeIndex() << ')';
      } else {
        reportUnmangleable(SOPE->getBeginLoc(),
                           "unsupported sizeof... parameter pack");
      }
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *ME = dyn_cast<MemberExpr>(E)) {
      if (const auto *FD = dyn_cast<FieldDecl>(ME->getMemberDecl())) {
        if (FD->isAnonymousStructOrUnion()) {
          mangleExpr(ME->getBase());
          CurrentLoc = SavedLoc;
          return;
        }
      }
      Out << "@e(mem," << (ME->isArrow() ? "arrow" : "dot") << ',';
      mangleExpr(ME->getBase());
      Out << ',';
      mangleUnqualifiedName(ME->getMemberDecl());
      if (ME->hasExplicitTemplateArgs())
        mangleTemplateArgs(extractTemplateArgs(ME->template_arguments()));
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *EVEE = dyn_cast<ExtVectorElementExpr>(E)) {
      Out << "@e(mem," << (EVEE->isArrow() ? "arrow" : "dot") << ',';
      mangleExpr(EVEE->getBase());
      Out << ',';
      mangleIdent(&EVEE->getAccessor());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *DSME = dyn_cast<CXXDependentScopeMemberExpr>(E)) {
      Out << "@e(dmem," << (DSME->isArrow() ? "arrow" : "dot") << ',';
      if (!DSME->isImplicitAccess())
        mangleExpr(DSME->getBase());
      else
        Out << "@e(this)";
      Out << ',';
      SmallVector<PathSegment, 8> Segs;
      collectNNSSegments(DSME->getQualifier(), Segs);
      SmallVector<TemplateArgument, 4> Args;
      if (DSME->hasExplicitTemplateArgs())
        Args = extractTemplateArgs(DSME->template_arguments());
      Segs.push_back(PathSegment::makeDepName(
          DSME->getMemberNameInfo().getName(), DSME->hasExplicitTemplateArgs(),
          Args));
      manglePathSegments(Segs, PathRole::Inner);
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *UME = dyn_cast<UnresolvedMemberExpr>(E)) {
      Out << "@e(dmem," << (UME->isArrow() ? "arrow" : "dot") << ',';
      if (!UME->isImplicitAccess())
        mangleExpr(UME->getBase());
      else
        Out << "@e(this)";
      Out << ',';
      SmallVector<PathSegment, 8> Segs;
      collectNNSSegments(UME->getQualifier(), Segs);
      SmallVector<TemplateArgument, 4> Args;
      if (UME->hasExplicitTemplateArgs())
        Args = extractTemplateArgs(UME->template_arguments());
      Segs.push_back(PathSegment::makeDepName(
          UME->getMemberName(), UME->hasExplicitTemplateArgs(), Args));
      manglePathSegments(Segs, PathRole::Inner);
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *PDE = dyn_cast<CXXPseudoDestructorExpr>(E)) {
      Out << "@e(pdtor," << (PDE->isArrow() ? "arrow" : "dot") << ',';
      mangleExpr(PDE->getBase());
      Out << ',';
      QualType DestroyedTy = PDE->getDestroyedType();
      if (!DestroyedTy.isNull()) {
        mangleType(DestroyedTy);
      } else if (const IdentifierInfo *II = PDE->getDestroyedTypeIdentifier()) {
        SmallVector<PathSegment, 8> Segs;
        if (PDE->hasQualifier())
          collectNNSSegments(PDE->getQualifier(), Segs);
        else if (const TypeSourceInfo *ST = PDE->getScopeTypeInfo())
          collectTypeAsPathSegments(ST->getType(), Segs);
        Segs.push_back(PathSegment::makeDepName(DeclarationName(II), false, {}));
        Out << "t(";
        manglePathSegments(Segs, PathRole::Inner);
        Out << ')';
        registerSubst({});
      } else {
        reportUnmangleable(PDE->getBeginLoc(),
                           "pseudo-destructor without destroyed type");
      }
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *DSDRE = dyn_cast<DependentScopeDeclRefExpr>(E)) {
      Out << "@e(dref,";
      SmallVector<PathSegment, 8> Segs;
      collectNNSSegments(DSDRE->getQualifier(), Segs);
      SmallVector<TemplateArgument, 4> Args;
      if (DSDRE->hasExplicitTemplateArgs())
        Args = extractTemplateArgs(DSDRE->template_arguments());
      Segs.push_back(PathSegment::makeDepName(
          DSDRE->getDeclName(), DSDRE->hasExplicitTemplateArgs(), Args));
      manglePathSegments(Segs, PathRole::Inner);
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *ULE = dyn_cast<UnresolvedLookupExpr>(E)) {
      Out << "@e(ulookup,";
      SmallVector<PathSegment, 8> Segs;
      collectNNSSegments(ULE->getQualifier(), Segs);
      SmallVector<TemplateArgument, 4> Args;
      if (ULE->hasExplicitTemplateArgs())
        Args = extractTemplateArgs(ULE->template_arguments());
      Segs.push_back(PathSegment::makeDepName(
          ULE->getName(), ULE->hasExplicitTemplateArgs(), Args));
      manglePathSegments(Segs, PathRole::Inner);
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *PEE = dyn_cast<PackExpansionExpr>(E)) {
      Out << "@e(pexp,";
      mangleExpr(PEE->getPattern());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *FE = dyn_cast<CXXFoldExpr>(E)) {
      const Expr *LHS = FE->getLHS();
      const Expr *RHS = FE->getRHS();
      StringRef Dir;
      if (LHS && RHS)
        Dir = FE->isLeftFold() ? "bl" : "br";
      else if (LHS)
        Dir = "ur";
      else
        Dir = "ul";

      Out << "@e(fold," << Dir << ',' << mapBinaryOp(FE->getOperator()) << ',';
      if (LHS && RHS) {
        mangleExpr(LHS);
        Out << ',';
        mangleExpr(RHS);
      } else if (LHS) {
        mangleExpr(LHS);
      } else {
        mangleExpr(RHS);
      }
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *TE = dyn_cast<CXXTypeidExpr>(E)) {
      Out << "@e(typeid,";
      if (TE->isTypeOperand())
        mangleType(TE->getTypeOperand(getASTContext()));
      else
        mangleExpr(TE->getExprOperand());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *NE = dyn_cast<CXXNoexceptExpr>(E)) {
      Out << "@e(noexc,";
      mangleExpr(NE->getOperand());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *LE = dyn_cast<LambdaExpr>(E)) {
      Out << "@e(lam,";
      mangleTypePath(LE->getLambdaClass());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *NWE = dyn_cast<CXXNewExpr>(E)) {
      Out << "@e(new," << (NWE->isArray() ? "arr" : "1") << ',';
      if (NWE->getType()->isPointerType())
        mangleType(NWE->getAllocatedType());
      else if (const TypeSourceInfo *TSI = NWE->getAllocatedTypeSourceInfo())
        mangleType(TSI->getType());
      else
        reportUnmangleable(NWE->getBeginLoc(), "new-expression without type");
      Out << ",(";
      if (std::optional<const Expr *> ArrSize = NWE->getArraySize())
        mangleExpr(*ArrSize);
      Out << ')';
      if (NWE->getNumPlacementArgs() > 0) {
        Out << ",place,(";
        bool First = true;
        for (const Expr *PArg : NWE->placement_arguments()) {
          if (!First)
            Out << ',';
          First = false;
          mangleExpr(PArg);
        }
        Out << ')';
      }
      if (NWE->hasInitializer() && NWE->getInitializer()) {
        Out << ",init,";
        mangleExpr(NWE->getInitializer());
      }
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *DE = dyn_cast<CXXDeleteExpr>(E)) {
      Out << "@e(del," << (DE->isArrayFormAsWritten() ? "arr" : "1") << ',';
      mangleExpr(DE->getArgument());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *THE = dyn_cast<CXXThrowExpr>(E)) {
      Out << "@e(throw";
      if (const Expr *Sub = THE->getSubExpr()) {
        Out << ',';
        mangleExpr(Sub);
      }
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *ILE = dyn_cast<InitListExpr>(E)) {
      if (const InitListExpr *Syn = ILE->getSyntacticForm())
        ILE = Syn;
      Out << "@e(init";
      for (const Expr *Init : ILE->inits()) {
        Out << ',';
        mangleExpr(Init);
      }
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *DIE = dyn_cast<DesignatedInitExpr>(E)) {
      ArrayRef<DesignatedInitExpr::Designator> Desigs = DIE->designators();
      if (Desigs.empty()) {
        reportUnmangleable(DIE->getBeginLoc(), "empty designated initializer");
        CurrentLoc = SavedLoc;
        return;
      }
      for (const DesignatedInitExpr::Designator &D : Desigs) {
        if (!D.isFieldDesignator() || !D.getFieldName()) {
          reportUnmangleable(DIE->getBeginLoc(),
                             "non-field designated initializer");
          CurrentLoc = SavedLoc;
          return;
        }
      }
      for (const DesignatedInitExpr::Designator &D : Desigs) {
        Out << "@e(desig,";
        mangleIdent(D.getFieldName());
        Out << ',';
      }
      mangleExpr(DIE->getInit());
      for (size_t I = 0; I < Desigs.size(); ++I)
        Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *PLE = dyn_cast<ParenListExpr>(E)) {
      Out << "@e(plist";
      for (const Expr *Sub : PLE->exprs()) {
        Out << ',';
        mangleExpr(Sub);
      }
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *CLE = dyn_cast<CompoundLiteralExpr>(E)) {
      Out << "@e(compound,";
      if (const TypeSourceInfo *TSI = CLE->getTypeSourceInfo())
        mangleType(TSI->getType());
      else
        mangleType(CLE->getType());
      Out << ',';
      mangleExpr(CLE->getInitializer());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *CCE = dyn_cast<CXXConstructExpr>(E)) {
      // Covers both CXXConstructExpr and CXXTemporaryObjectExpr.
      Out << "@e(ctor,";
      mangleType(CCE->getType());
      for (const Expr *Arg : CCE->arguments()) {
        Out << ',';
        mangleExpr(Arg);
      }
      Out << ')';
      CurrentLoc = SavedLoc;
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
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *PLI = dyn_cast<CXXParenListInitExpr>(E)) {
      Out << "@e(ctor,";
      mangleType(PLI->getType());
      for (const Expr *Arg : PLI->getInitExprs()) {
        Out << ',';
        mangleExpr(Arg);
      }
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *IVIE = dyn_cast<ImplicitValueInitExpr>(E)) {
      Out << "@e(ctor,";
      mangleType(IVIE->getType());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *SVIE = dyn_cast<CXXScalarValueInitExpr>(E)) {
      Out << "@e(ctor,";
      mangleType(SVIE->getType());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *ICIE = dyn_cast<CXXInheritedCtorInitExpr>(E)) {
      Out << "@e(ctor,";
      mangleType(ICIE->getType());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *AILE = dyn_cast<ArrayInitLoopExpr>(E)) {
      const OpaqueValueExpr *Common = AILE->getCommonExpr();
      if (Common && Common->getSourceExpr()) {
        Out << "@e(ctor,";
        mangleType(AILE->getType());
        Out << ',';
        mangleExpr(Common->getSourceExpr());
        Out << ')';
      } else {
        reportUnmangleable(AILE->getBeginLoc(),
                           "array init loop without source expression");
      }
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *CSE = dyn_cast<ConceptSpecializationExpr>(E)) {
      Out << "@e(concept,";
      mangleDeclPath(CSE->getNamedConcept(), PathRole::Inner);
      Out << ',';
      mangleTemplateArgs(CSE->getTemplateArguments());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *RE = dyn_cast<RequiresExpr>(E)) {
      Out << "@e(reqexpr,(";
      unsigned MyDepth = RequiresDepth++;
      SmallVector<const ParmVarDecl *, 4> AddedParams;
      ArrayRef<ParmVarDecl *> LocalParams = RE->getLocalParameters();
      for (unsigned I = 0; I < LocalParams.size(); ++I) {
        if (I)
          Out << ',';
        mangleType(LocalParams[I]->getType());
        RequiresParams[LocalParams[I]] = {MyDepth, I};
        AddedParams.push_back(LocalParams[I]);
      }
      Out << ')';

      ArrayRef<concepts::Requirement *> Reqs = RE->getRequirements();
      if (Reqs.empty()) {
        reportUnmangleable(RE->getBeginLoc(), "empty requires-expression");
      }
      for (const concepts::Requirement *R : Reqs) {
        Out << ',';
        switch (R->getKind()) {
        case concepts::Requirement::RK_Simple: {
          const auto *ER = cast<concepts::ExprRequirement>(R);
          if (ER->isExprSubstitutionFailure()) {
            reportUnmangleable(RE->getBeginLoc(),
                               "substitution-failed simple requirement");
          } else {
            Out << "simple,";
            mangleExpr(ER->getExpr());
          }
          break;
        }
        case concepts::Requirement::RK_Type: {
          const auto *TR = cast<concepts::TypeRequirement>(R);
          if (TR->isSubstitutionFailure()) {
            reportUnmangleable(RE->getBeginLoc(),
                               "substitution-failed type requirement");
          } else {
            Out << "type,";
            mangleType(TR->getType()->getType());
          }
          break;
        }
        case concepts::Requirement::RK_Compound: {
          const auto *ER = cast<concepts::ExprRequirement>(R);
          if (ER->isExprSubstitutionFailure()) {
            reportUnmangleable(RE->getBeginLoc(),
                               "substitution-failed compound requirement");
            break;
          }
          Out << "compound,"
              << (ER->hasNoexceptRequirement() ? "noexc," : "0,");
          mangleExpr(ER->getExpr());
          const auto &RTR = ER->getReturnTypeRequirement();
          if (!RTR.isEmpty()) {
            if (RTR.isSubstitutionFailure()) {
              reportUnmangleable(
                  RE->getBeginLoc(),
                  "substitution-failed compound return-type requirement");
            } else if (RTR.isTypeConstraint()) {
              const TypeConstraint *TC = RTR.getTypeConstraint();
              Out << ',';
              SmallVector<TemplateArgument, 4> TCArgs;
              if (TC->hasExplicitTemplateArgs())
                TCArgs = extractTemplateArgs(
                    TC->getTemplateArgsAsWritten()->arguments());
              mangleTemplateIdPath(TC->getNamedConcept(), TCArgs);
            }
          }
          break;
        }
        case concepts::Requirement::RK_Nested: {
          const auto *NR = cast<concepts::NestedRequirement>(R);
          if (NR->hasInvalidConstraint()) {
            reportUnmangleable(RE->getBeginLoc(), "invalid nested requirement");
          } else {
            Out << "nested,";
            mangleExpr(NR->getConstraintExpr());
          }
          break;
        }
        }
      }

      for (const ParmVarDecl *P : AddedParams)
        RequiresParams.erase(P);
      --RequiresDepth;

      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *TTE = dyn_cast<TypeTraitExpr>(E)) {
      if (isHLSLTypeTrait(TTE->getTrait())) {
        reportUnmangleable(TTE->getBeginLoc(), "HLSL type trait");
        CurrentLoc = SavedLoc;
        return;
      }
      Out << "@e(typetrait,";
      mangleIdent(getTraitSpelling(TTE->getTrait()));
      for (const TypeSourceInfo *Arg : TTE->getArgs()) {
        Out << ',';
        mangleType(Arg->getType());
      }
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *ATTE = dyn_cast<ArrayTypeTraitExpr>(E)) {
      if (ATTE->getDimensionExpression() != nullptr) {
        reportUnmangleable(ATTE->getBeginLoc(),
                           "dimensioned array type trait");
        CurrentLoc = SavedLoc;
        return;
      }
      Out << "@e(arrtrait,";
      mangleIdent(getTraitSpelling(ATTE->getTrait()));
      Out << ',';
      mangleType(ATTE->getQueriedType());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *ETE = dyn_cast<ExpressionTraitExpr>(E)) {
      Out << "@e(exprtrait,";
      mangleIdent(getTraitSpelling(ETE->getTrait()));
      Out << ',';
      mangleExpr(ETE->getQueriedExpression());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *PE = dyn_cast<PredefinedExpr>(E)) {
      Out << "@e(predef,";
      if (PE->getIdentKind() == PredefinedIdentKind::PrettyFunctionNoVirtual)
        mangleIdent("__PRETTY_FUNCTION__");
      else
        mangleIdent(PE->getIdentKindName());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *SLE = dyn_cast<SourceLocExpr>(E)) {
      Out << "@e(srcloc,";
      mangleIdent(SLE->getBuiltinStr());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *OOE = dyn_cast<OffsetOfExpr>(E)) {
      Out << "@e(offsetof,";
      mangleType(OOE->getTypeSourceInfo()->getType());
      for (unsigned I = 0, N = OOE->getNumComponents(); I < N; ++I) {
        const OffsetOfNode &Comp = OOE->getComponent(I);
        switch (Comp.getKind()) {
        case OffsetOfNode::Field:
          Out << '.';
          mangleFieldRef(Comp.getField());
          break;
        case OffsetOfNode::Identifier:
          Out << '.';
          mangleIdent(Comp.getFieldName());
          break;
        case OffsetOfNode::Base: {
          const CXXBaseSpecifier *BS = Comp.getBase();
          if (const CXXRecordDecl *BaseRD =
                  BS->getType()->getAsCXXRecordDecl()) {
            Out << (BS->isVirtual() ? ".@vbase(" : ".@base(");
            mangleTypePath(BaseRD);
            Out << ')';
          } else {
            reportUnmangleable(OOE->getBeginLoc(),
                               "dependent base in offsetof");
          }
          break;
        }
        case OffsetOfNode::Array: {
          const Expr *IdxE = OOE->getIndexExpr(Comp.getArrayExprIndex());
          Expr::EvalResult Res;
          if (!IdxE->isValueDependent() &&
              IdxE->EvaluateAsInt(Res, getASTContext()) && Res.Val.isInt() &&
              Res.Val.getInt().isNonNegative()) {
            Out << '[';
            mangleAPIntUnsigned(Res.Val.getInt());
            Out << ']';
          } else {
            reportUnmangleable(IdxE->getBeginLoc(),
                               "dependent array index in offsetof");
          }
          break;
        }
        }
      }
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *VAE = dyn_cast<VAArgExpr>(E)) {
      Out << "@e(vaarg,";
      if (const TypeSourceInfo *TSI = VAE->getWrittenTypeInfo())
        mangleType(TSI->getType());
      else
        mangleType(VAE->getType());
      Out << ',';
      mangleExpr(VAE->getSubExpr());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *AE = dyn_cast<AtomicExpr>(E)) {
      if (AE->isOpenCL() || AE->isHIP()) {
        reportUnmangleable(AE->getBeginLoc(), "OpenCL/HIP atomic expression");
        CurrentLoc = SavedLoc;
        return;
      }
      Out << "@e(atomic,";
      mangleIdent(AE->getOpAsString());
      const Expr *const *SubExprs = AE->getSubExprs();
      for (unsigned I = 0, N = AE->getNumSubExprs(); I < N; ++I) {
        Out << ',';
        mangleExpr(SubExprs[I]);
      }
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *CVE = dyn_cast<ConvertVectorExpr>(E)) {
      Out << "@e(vecconv,";
      if (const TypeSourceInfo *TSI = CVE->getTypeSourceInfo())
        mangleType(TSI->getType());
      else
        mangleType(CVE->getType());
      Out << ',';
      mangleExpr(CVE->getSrcExpr());
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    if (const auto *SVE = dyn_cast<ShuffleVectorExpr>(E)) {
      if (SVE->getNumSubExprs() < 2) {
        reportUnmangleable(SVE->getBeginLoc(),
                           "malformed __builtin_shufflevector");
        CurrentLoc = SavedLoc;
        return;
      }
      Out << "@e(vecshuf,";
      for (unsigned I = 0, N = SVE->getNumSubExprs(); I < N; ++I) {
        if (I)
          Out << ',';
        mangleExpr(SVE->getExpr(I));
      }
      Out << ')';
      CurrentLoc = SavedLoc;
      return;
    }

    reportUnmangleable(E->getBeginLoc(), E->getStmtClassName());
    CurrentLoc = SavedLoc;
  }

  void mangleTemplateArg(const TemplateArgument &Arg) {
    switch (Arg.getKind()) {
    case TemplateArgument::Null:
      reportUnmangleable(CurrentLoc, "null template argument");
      return;

    case TemplateArgument::Type:
      mangleType(Arg.getAsType());
      return;

    case TemplateArgument::Integral:
      Out << "@val(";
      mangleType(Arg.getIntegralType());
      Out << ',';
      if (Arg.getIntegralType()->isBooleanType())
        Out << (Arg.getAsIntegral().getBoolValue() ? "true" : "false");
      else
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
      QualType ParamTy = Arg.getParamTypeForDecl();
      Out << "@val(";
      mangleType(ParamTy);
      Out << ',';
      if (ParamTy->isMemberPointerType()) {
        Out << "mptr:";
        if (D)
          mangleDeclPath(D, PathRole::Inner);
        else
          Out << "null";
      } else if (const auto *TPOD =
                     dyn_cast_or_null<TemplateParamObjectDecl>(D)) {
        Out << "ref:@val(";
        mangleType(TPOD->getType());
        Out << ',';
        mangleAPValue(TPOD->getValue(), TPOD->getType());
        Out << ')';
      } else if (D) {
        Out << "ref:";
        mangleDeclPath(D, PathRole::Inner);
      } else {
        Out << "null";
      }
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
      mangleTemplateTemplateArg(Arg.getAsTemplate());
      return;

    case TemplateArgument::TemplateExpansion:
      Out << "@pack(";
      mangleTemplateTemplateArg(Arg.getAsTemplateOrTemplatePattern());
      Out << ')';
      return;

    case TemplateArgument::Expression:
      mangleExpr(Arg.getAsExpr());
      return;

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
    llvm_unreachable("Unhandled TemplateArgument::ArgKind");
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
    case BuiltinType::Void:       Out << "void";   return;
    case BuiltinType::Bool:       Out << "bool";   return;
    case BuiltinType::Char_S:
    case BuiltinType::Char_U:     Out << "char";   return;
    case BuiltinType::SChar:      Out << "s8";     return;
    case BuiltinType::UChar:      Out << "u8";     return;
    case BuiltinType::Short:      Out << "i16";    return;
    case BuiltinType::UShort:     Out << "u16";    return;
    case BuiltinType::Int32:      Out << "i32";    return;
    case BuiltinType::UInt32:     Out << "u32";    return;
    case BuiltinType::Int:        Out << "i64";    return;
    case BuiltinType::UInt:       Out << "u64";    return;
    case BuiltinType::Long:       Out << "long";   return;
    case BuiltinType::ULong:      Out << "ulong";  return;
    case BuiltinType::LongLong:   Out << "llong";  return;
    case BuiltinType::ULongLong:  Out << "ullong"; return;
    case BuiltinType::Int128:     Out << "i128";   return;
    case BuiltinType::UInt128:    Out << "u128";   return;
    case BuiltinType::WChar_S:
    case BuiltinType::WChar_U:    Out << "wchar";  return;
    case BuiltinType::Char8:      Out << "c8";     return;
    case BuiltinType::Char16:     Out << "c16";    return;
    case BuiltinType::Char32:     Out << "c32";    return;
    case BuiltinType::Float16:    Out << "f16";    return;
    case BuiltinType::BFloat16:   Out << "bf16";   return;
    case BuiltinType::Float:      Out << "f32";    return;
    case BuiltinType::Double:     Out << "f64";    return;
    case BuiltinType::Float128:   Out << "f128";   return;
    case BuiltinType::LongDouble: Out << "ldbl";   return;
    case BuiltinType::NullPtr:    Out << "null_t"; return;
    default:
      reportUnmangleable(
          CurrentLoc,
          T->getName(getASTContext().getPrintingPolicy()));
      return;
    }
  }

  /// Strips transparent sugar / deduced wrappers before checking or registering
  /// type substitutions so we never register a wrapper that emits no syntax.
  /// When `PreserveDeducedTypes` is true (original function template signatures
  /// per §5.1), `AutoType` and `DeducedTemplateSpecializationType` placeholders
  /// are NEVER desugared to their deduced types.
  QualType unwrapTransparentType(QualType T, bool &ContainsDeduced) const {
    ContainsDeduced = false;
    if (T.isNull())
      return T;
    ASTContext &Ctx = getASTContext();

    if (PreserveDeducedTypes && T->getContainedDeducedType() != nullptr) {
      ContainsDeduced = true;
      while (true) {
        SplitQualType Split = T.split();
        const Type *Ty = Split.Ty;
        if (isa<AutoType>(Ty) || isa<DeducedTemplateSpecializationType>(Ty))
          break;
        if (const auto *DT = dyn_cast<DecltypeType>(Ty)) {
          if (!DT->isDependentType() && !DT->getUnderlyingType().isNull()) {
            T = Ctx.getQualifiedType(DT->getUnderlyingType(), Split.Quals);
            continue;
          }
          break;
        }
        if (const auto *TOT = dyn_cast<TypeOfType>(Ty)) {
          T = Ctx.getQualifiedType(TOT->getUnmodifiedType(), Split.Quals);
          continue;
        }
        if (const auto *PIT = dyn_cast<PackIndexingType>(Ty)) {
          if (PIT->hasSelectedType()) {
            T = Ctx.getQualifiedType(PIT->getSelectedType(), Split.Quals);
            continue;
          }
          break;
        }
        QualType Desugared = T.getSingleStepDesugaredType(Ctx);
        if (Desugared == T)
          break;
        T = Desugared;
      }
      return T;
    }

    while (true) {
      T = Ctx.getCanonicalType(T);
      SplitQualType Split = T.split();
      const Type *Ty = Split.Ty;

      if (const auto *AT = dyn_cast<AutoType>(Ty)) {
        if (!PreserveDeducedTypes && AT->isDeduced() &&
            !AT->getDeducedType().isNull()) {
          T = Ctx.getQualifiedType(AT->getDeducedType(), Split.Quals);
          continue;
        }
      } else if (const auto *DTST =
                     dyn_cast<DeducedTemplateSpecializationType>(Ty)) {
        if (!PreserveDeducedTypes && DTST->isDeduced() &&
            !DTST->getDeducedType().isNull()) {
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
      reportUnmangleable(CurrentLoc, "null type");
      return;
    }

    bool ContainsDeduced = false;
    QualType Canon = unwrapTransparentType(T, ContainsDeduced);
    SplitQualType Split = Canon.split();
    Qualifiers Q = Split.Quals;
    const Type *Ty = Split.Ty;
    QualType SubstKey = ContainsDeduced ? QualType() : Canon;

    // 1. CVR の修飾を 1 段ずつ `c:v:r:` の順に書く。5.2 に無い修飾（番地の空間など）は表せない。
    Qualifiers Extra = Q;
    Extra.removeCVRQualifiers();
    if (!Extra.empty()) {
      reportUnmangleable(CurrentLoc, Extra.getAsString());
      return;
    }

    if (Q.hasConst() || Q.hasVolatile() || Q.hasRestrict()) {
      if (std::optional<uint64_t> Id = findTypeSubst(SubstKey)) {
        emitBackref(*Id);
        return;
      }

      ASTContext &Ctx = getASTContext();
      if (Q.hasConst()) {
        Q.removeConst();
        Out << "c:";
        mangleType(Ctx.getQualifiedType(Ty, Q));
        registerTypeSubst(SubstKey);
        return;
      }
      if (Q.hasVolatile()) {
        Q.removeVolatile();
        Out << "v:";
        mangleType(Ctx.getQualifiedType(Ty, Q));
        registerTypeSubst(SubstKey);
        return;
      }
      if (Q.hasRestrict()) {
        Q.removeRestrict();
        Out << "r:";
        mangleType(Ctx.getQualifiedType(Ty, Q));
        registerTypeSubst(SubstKey);
        return;
      }
    }

    // 2. Builtin / primitive types are never registered (§5.3).
    if (const auto *BT = dyn_cast<BuiltinType>(Ty)) {
      mangleBuiltinType(BT);
      return;
    }
    // 整数を幅と符号で書く形では、列挙は値を持つ整数の型と同じ（列挙の名前を持たない言語の型と同じ文字列になる）。
    if (NormalizeIntegers)
      if (const auto *ET = dyn_cast<EnumType>(Ty)) {
        QualType Integer = ET->getDecl()->getDefinitionOrSelf()->getIntegerType();
        if (!Integer.isNull()) {
          mangleType(Integer);
          return;
        }
      }

    // `auto` / `decltype(auto)` (unconstrained primitives, unregistered) and
    // constrained `@cauto(...)` / `@cdauto(...)` (registered compound types).
    if (const auto *AT = dyn_cast<AutoType>(Ty)) {
      if (AT->isGNUAutoType()) {
        reportUnmangleable(CurrentLoc, "GNU __auto_type");
        return;
      }
      if (!AT->isConstrained()) {
        Out << (AT->isDecltypeAuto() ? "dauto_t" : "auto_t");
        return;
      }
      ASTContext &Ctx = getASTContext();
      QualType AutoKey = Ctx.getCanonicalType(Ctx.getAutoType(
          DeducedKind::Undeduced, QualType(), AT->getKeyword(),
          AT->getTypeConstraintConcept(), AT->getTypeConstraintArguments()));
      if (std::optional<uint64_t> Id = findTypeSubst(AutoKey)) {
        emitBackref(*Id);
        return;
      }
      Out << (AT->isDecltypeAuto() ? "@cdauto(" : "@cauto(");
      mangleTemplateIdPath(AT->getTypeConstraintConcept(),
                           AT->getTypeConstraintArguments());
      Out << ')';
      registerTypeSubst(AutoKey);
      return;
    }

    // C++17 CTAD placeholder type (`@ctad(<decl_path>)`).
    if (const auto *DTST = dyn_cast<DeducedTemplateSpecializationType>(Ty)) {
      ASTContext &Ctx = getASTContext();
      QualType CtadKey =
          Ctx.getCanonicalType(Ctx.getDeducedTemplateSpecializationType(
              DeducedKind::Undeduced, QualType(), ElaboratedTypeKeyword::None,
              DTST->getTemplateName()));
      if (std::optional<uint64_t> Id = findTypeSubst(CtadKey)) {
        emitBackref(*Id);
        return;
      }
      SmallVector<PathSegment, 8> Segs;
      collectTemplateNameSegments(DTST->getTemplateName(), /*HasArgs=*/false,
                                  {}, QualType(), Segs);
      Out << "@ctad(";
      manglePathSegments(Segs, PathRole::Inner);
      Out << ')';
      registerTypeSubst(CtadKey);
      return;
    }

    // 3. クラスと列挙の型。`t(path)` の項か、同じ宣言の接頭辞の項（`std::vector<int>::swap(std::vector<int>&)`
    //    の `&#2`）があれば `#<k>` にする。無ければ `t(path)` を書き、道の接頭辞の後に `t(...)` を 1 件登録する
    //    （5.3 の 2）。（Clang 23 では InjectedClassNameType も TagType を継ぐので、RecordType と EnumType を名指す。）
    if (isa<RecordType>(Ty) || isa<EnumType>(Ty)) {
      const TagDecl *TD = cast<TagType>(Ty)->getDecl();
      std::optional<uint64_t> Id = findTypeSubst(SubstKey);
      if (!Id)
        Id = findSubst(declKey(SubstKind::Decl, TD));
      if (Id) {
        emitBackref(*Id);
        return;
      }
      Out << "t(";
      mangleTypePath(TD);
      Out << ')';
      registerTypeSubst(SubstKey);
      return;
    }

    // 4. ほかの基本でない型：一度出た型は `#<k>`、無ければ書いて、出し終えた時に登録する。
    if (std::optional<uint64_t> Id = findTypeSubst(SubstKey)) {
      emitBackref(*Id);
      return;
    }

    switch (Ty->getTypeClass()) {
    case Type::Pointer:
      Out << '*';
      mangleType(cast<PointerType>(Ty)->getPointeeType());
      registerTypeSubst(SubstKey);
      return;

    case Type::LValueReference: {
      const auto *LRT = cast<LValueReferenceType>(Ty);
      if (ContainsDeduced) {
        // Preserve `auto&&` vs `auto&` as written even if `auto` was deduced to
        // an lvalue reference and collapsed into LValueReferenceType.
        Out << (LRT->isSpelledAsLValue() ? "&" : "&&");
        mangleType(LRT->getPointeeTypeAsWritten());
      } else {
        Out << '&';
        mangleType(LRT->getPointeeType());
      }
      registerTypeSubst(SubstKey);
      return;
    }

    case Type::RValueReference: {
      const auto *RRT = cast<RValueReferenceType>(Ty);
      Out << "&&";
      mangleType(ContainsDeduced ? RRT->getPointeeTypeAsWritten()
                                 : RRT->getPointeeType());
      registerTypeSubst(SubstKey);
      return;
    }

    case Type::ConstantArray:
    case Type::ArrayParameter: {
      const auto *CAT = cast<ConstantArrayType>(Ty);
      Out << '[';
      mangleAPIntUnsigned(CAT->getSize());
      Out << ']';
      mangleType(CAT->getElementType());
      registerTypeSubst(SubstKey);
      return;
    }

    case Type::IncompleteArray:
      Out << "[]";
      mangleType(cast<IncompleteArrayType>(Ty)->getElementType());
      registerTypeSubst(SubstKey);
      return;

    case Type::VariableArray:
      Out << "[?]";
      mangleType(cast<VariableArrayType>(Ty)->getElementType());
      registerTypeSubst(SubstKey);
      return;

    case Type::DependentSizedArray: {
      const auto *DSAT = cast<DependentSizedArrayType>(Ty);
      Out << '[';
      mangleExpr(DSAT->getSizeExpr());
      Out << ']';
      mangleType(DSAT->getElementType());
      registerTypeSubst(SubstKey);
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
        reportUnmangleable(CurrentLoc, "member pointer without class type");
        return;
      }
      Out << ',';
      mangleType(MPT->getPointeeType());
      Out << ')';
      registerTypeSubst(SubstKey);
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
      registerTypeSubst(SubstKey);
      return;
    }

    case Type::FunctionNoProto: {
      const auto *FNPT = cast<FunctionNoProtoType>(Ty);
      Out << "f()->";
      mangleType(FNPT->getReturnType());
      registerTypeSubst(SubstKey);
      return;
    }

    case Type::InjectedClassName:
    case Type::TemplateSpecialization:
    case Type::DependentName:
    case Type::UnresolvedUsing:
    case Type::UnaryTransform: {
      SmallVector<PathSegment, 8> Segs;
      collectTypeAsPathSegments(Canon, Segs);
      if (Segs.empty())
        return;
      Out << "t(";
      manglePathSegments(Segs, PathRole::Inner);
      Out << ')';
      registerTypeSubst(SubstKey);
      return;
    }

    case Type::TemplateTypeParm: {
      const auto *TTPT = cast<TemplateTypeParmType>(Ty);
      Out << "@tp(" << TTPT->getDepth() << ',' << TTPT->getIndex() << ')';
      registerTypeSubst(SubstKey);
      return;
    }

    case Type::SubstTemplateTypeParmPack: {
      const TemplateTypeParmDecl *TTP =
          cast<SubstTemplateTypeParmPackType>(Ty)->getReplacedParameter();
      Out << "@tp(" << TTP->getDepth() << ',' << TTP->getIndex() << ')';
      registerTypeSubst(SubstKey);
      return;
    }

    case Type::Decltype: {
      const auto *DT = cast<DecltypeType>(Ty);
      Out << "@decltype(";
      mangleExpr(DT->getUnderlyingExpr());
      Out << ')';
      registerTypeSubst(SubstKey);
      return;
    }

    case Type::TypeOfExpr: {
      const auto *TOE = cast<TypeOfExprType>(Ty);
      Out << "@decltype(";
      mangleExpr(TOE->getUnderlyingExpr());
      Out << ')';
      registerTypeSubst(SubstKey);
      return;
    }

    case Type::PackExpansion:
      Out << "@pexp(";
      mangleType(cast<PackExpansionType>(Ty)->getPattern());
      Out << ')';
      registerTypeSubst(SubstKey);
      return;

    case Type::PackIndexing: {
      const auto *PIT = cast<PackIndexingType>(Ty);
      Out << "@packidx(";
      mangleType(PIT->getPattern());
      Out << ',';
      mangleExpr(PIT->getIndexExpr());
      Out << ')';
      registerTypeSubst(SubstKey);
      return;
    }

    case Type::Vector:
    case Type::ExtVector: {
      const auto *VT = cast<VectorType>(Ty);
      if (VT->getVectorKind() != VectorKind::Generic) {
        reportUnmangleable(CurrentLoc, "target-specific vector kind");
        return;
      }
      Out << "@vec(" << VT->getNumElements() << ',';
      mangleType(VT->getElementType());
      Out << ')';
      registerTypeSubst(SubstKey);
      return;
    }

    case Type::BitInt: {
      const auto *BIT = cast<BitIntType>(Ty);
      Out << "@bitint(" << (BIT->isUnsigned() ? 'u' : 's') << ','
          << BIT->getNumBits() << ')';
      registerTypeSubst(SubstKey);
      return;
    }

    case Type::Atomic:
      Out << "@atomic(";
      mangleType(cast<AtomicType>(Ty)->getValueType());
      Out << ')';
      registerTypeSubst(SubstKey);
      return;

    case Type::Complex:
      Out << "@complex(";
      mangleType(cast<ComplexType>(Ty)->getElementType());
      Out << ')';
      registerTypeSubst(SubstKey);
      return;

    // Non-Nocturne / non-C++23 extension types -> hard diagnostic.
    case Type::ObjCObjectPointer:
    case Type::ObjCInterface:
    case Type::ObjCObject:
      reportUnmangleable(CurrentLoc, "Objective-C type");
      return;

    case Type::HLSLAttributedResource:
    case Type::HLSLInlineSpirv:
      reportUnmangleable(CurrentLoc, "HLSL type");
      return;

    case Type::Pipe:
      reportUnmangleable(CurrentLoc, "OpenCL pipe type");
      return;

    case Type::BlockPointer:
      reportUnmangleable(CurrentLoc, "block pointer type");
      return;

    case Type::ConstantMatrix:
    case Type::DependentSizedMatrix:
      reportUnmangleable(CurrentLoc, "matrix extension type");
      return;

    // 依存する長さは、配列の `[expr]` と同じく、uint の位置に expr を置く。
    case Type::DependentSizedExtVector: {
      const auto *DT = cast<DependentSizedExtVectorType>(Ty);
      Out << "@vec(";
      mangleExpr(DT->getSizeExpr());
      Out << ',';
      mangleType(DT->getElementType());
      Out << ')';
      registerTypeSubst(SubstKey);
      return;
    }

    case Type::DependentVector: {
      const auto *DT = cast<DependentVectorType>(Ty);
      if (DT->getVectorKind() != VectorKind::Generic) {
        reportUnmangleable(CurrentLoc, "target-specific vector kind");
        return;
      }
      // vector_size の長さは byte の数なので、要素の数 N / sizeof(T) にする。
      Out << "@vec(@e(bop,div,";
      mangleExpr(DT->getSizeExpr());
      Out << ",@e(trait,sizeof,";
      mangleType(DT->getElementType());
      Out << ")),";
      mangleType(DT->getElementType());
      Out << ')';
      registerTypeSubst(SubstKey);
      return;
    }

    case Type::DependentBitInt: {
      const auto *DT = cast<DependentBitIntType>(Ty);
      Out << "@bitint(" << (DT->isUnsigned() ? 'u' : 's') << ',';
      mangleExpr(DT->getNumBitsExpr());
      Out << ')';
      registerTypeSubst(SubstKey);
      return;
    }

    case Type::DependentAddressSpace:
      reportUnmangleable(CurrentLoc, "dependent address space type");
      return;

    case Type::OverflowBehavior:
      reportUnmangleable(CurrentLoc, "overflow behavior extension type");
      return;

    case Type::SubstBuiltinTemplatePack:
      reportUnmangleable(CurrentLoc, "substituted builtin template pack type");
      return;

    // Builtin / Auto / DeducedTemplateSpecialization / Record / Enum / sugar
    // handled above.
    case Type::Builtin:
    case Type::Auto:
    case Type::DeducedTemplateSpecialization:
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

  /// 前向きの CFI の型の文字列：`f(` 引数 `)` 修飾 [`w`] `->` 結果（5.1 の mqual
  /// の順で、`w` は最後）。整数と列挙は幅と符号で書く（docs/nocturne-native-abi.md の §0）。
  void mangleCFIFunctionType(const FunctionProtoType *FPT, bool Wide) {
    Out << "f(";
    mangleParamList(FPT);
    Out << ')';
    mangleMethodQuals(FPT, /*IsExplicitObjectMethod=*/false);
    if (Wide)
      Out << 'w';
    Out << "->";
    mangleType(FPT->getReturnType());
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

  if (const auto *TPOD = dyn_cast<TemplateParamObjectDecl>(ND)) {
    NocturneNameMangler Mangler(*this, Out);
    Out << "N!tpo:";
    Mangler.mangleType(TPOD->getType());
    Out << ',';
    Mangler.mangleAPValue(TPOD->getValue(), TPOD->getType());
    return;
  }

  NocturneNameMangler Mangler(*this, Out);
  Out << "N!";
  Mangler.mangleEncoding(GD, PathRole::Outermost);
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
  Mangler.mangleEncoding(GlobalDecl(MD), PathRole::Outermost);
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
  Mangler.mangleEncoding(GlobalDecl(DD, Dtor_Unified), PathRole::Outermost);
}

void NocturneMangleContextImpl::mangleReferenceTemporary(
    const VarDecl *D, unsigned ManglingNumber, raw_ostream &Out) {
  // N!tmp:<uint>:<decl_path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!tmp:" << ManglingNumber << ':';
  Mangler.mangleDeclPath(D, PathRole::Outermost);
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

void NocturneMangleContextImpl::mangleCFIFunctionType(
    const FunctionProtoType *FnType, bool Wide, raw_ostream &Out) {
  NocturneNameMangler Mangler(*this, Out, /*NormalizeIntegers=*/true);
  Mangler.mangleCFIFunctionType(FnType, Wide);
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
  Mangler.mangleDeclPath(D, PathRole::Outermost);
}

void NocturneMangleContextImpl::mangleDynamicInitializer(const VarDecl *D,
                                                         raw_ostream &Out) {
  // N!init:<decl_path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!init:";
  Mangler.mangleDeclPath(D, PathRole::Outermost);
}

void NocturneMangleContextImpl::mangleDynamicAtExitDestructor(
    const VarDecl *D, raw_ostream &Out) {
  // N!fini:<decl_path> (§5.1)
  NocturneNameMangler Mangler(*this, Out);
  Out << "N!fini:";
  Mangler.mangleDeclPath(D, PathRole::Outermost);
}

void NocturneMangleContextImpl::mangleSEHFilterExpression(GlobalDecl,
                                                          raw_ostream &) {
  llvm_unreachable("Nocturne does not use SEH");
}

void NocturneMangleContextImpl::mangleSEHFinallyBlock(GlobalDecl,
                                                     raw_ostream &) {
  llvm_unreachable("Nocturne does not use SEH");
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
