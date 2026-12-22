//===--- NocturneAttributes.cpp - Nocturne の印を IR に付ける -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// ソースの印（Nocturne の docs/nos.md の 5.3）と呼び出しの形の印（3.5）を IR に
// 付け（形は llvm/IR/NOSAttributes.h）、関数の任意の道（3.12）を組む。
//
//===----------------------------------------------------------------------===//

#include "ABIInfo.h"
#include "ABIInfoImpl.h"
#include "CodeGenModule.h"
#include "NocturneTypes.h"
#include "TargetInfo.h"
#include "common/nos.h"
#include "clang/AST/Attr.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/NocturneMarks.h"
#include "clang/Basic/DiagnosticFrontend.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/CodeGen/CGFunctionInfo.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/Analysis/VectorUtils.h"
#include "llvm/BinaryFormat/NOSCondition.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/InstIterator.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/NOSAttributes.h"
#include "llvm/Support/Endian.h"
#include "llvm/Transforms/Utils/Cloning.h"

using namespace clang;
using namespace CodeGen;
namespace nos = llvm::nos;

//===----------------------------------------------------------------------===//
// 印
//===----------------------------------------------------------------------===//

/// 印を表す文字列の属性。付け直す前に全部を外す。
static constexpr llvm::StringLiteral MarkAttrs[] = {
    nos::GateAttr,    nos::ImportAttr, nos::OptionalAttr,
    nos::AssumesAttr, nos::TableAttr,  nos::PathsAttr};

static void removeAttribute(llvm::GlobalObject &GO, StringRef Kind) {
  if (auto *F = dyn_cast<llvm::Function>(&GO))
    F->removeFnAttr(Kind);
  else if (auto *V = dyn_cast<llvm::GlobalVariable>(&GO))
    V->setAttributes(V->getAttributes().removeAttribute(V->getContext(), Kind));
}

/// FD の道の条件（照らす順）。書いた宣言のどれかが持つ（Sema が並びの一致を
/// 確かめてある）。定義なら、翻訳単位の全部の関数に作る道（--path=）を続ける。
static std::string pathConditions(const FunctionDecl &FD, bool Definition,
                                  ArrayRef<std::string> UnitPaths) {
  SmallVector<StringRef, 4> Conditions;
  for (const FunctionDecl *Redecl : FD.redecls()) {
    if (!Redecl->hasAttr<NocturnePathAttr>())
      continue;
    for (const auto *Path : Redecl->specific_attrs<NocturnePathAttr>())
      Conditions.push_back(Path->getCondition());
    break;
  }
  if (Definition)
    for (const std::string &Condition : UnitPaths)
      if (!llvm::is_contained(Conditions, Condition))
        Conditions.push_back(Condition);
  return llvm::join(Conditions, StringRef(&nos::PathSeparator, 1));
}

/// コンパイラーが出す参照の相手 GO（OS のライブラリー Library の物）をインポート
/// にするか。自分のイメージが定義する物と、OS のライブラリーを結ばない環境
/// （user のほか）の物はしない。
static bool importsRuntime(const LangOptions &Lang, const CodeGenOptions &Opts,
                           const llvm::GlobalObject &GO, StringRef Library) {
  return GO.isDeclaration() &&
         Lang.getNocturneEnvironment() ==
             LangOptions::NocturneEnvironmentKind::User &&
         Library != Opts.NocturneImageName;
}

void CodeGenModule::setNocturneMarks(llvm::GlobalValue *GV,
                                     const NamedDecl *D) const {
  GV->setDLLStorageClass(llvm::GlobalValue::DefaultStorageClass);
  auto *GO = dyn_cast<llvm::GlobalObject>(GV);
  if (GO)
    for (StringRef Kind : MarkAttrs)
      removeAttribute(*GO, Kind);
  if (!D)
    return;

  const auto *Export = getNocturneMark<NocturneExportAttr>(*D);
  const auto *Import = getNocturneMark<NocturneImportAttr>(*D);
  bool Definition = !GV->isDeclarationForLinker();

  // 転送：定義の無い宣言に二つの印（Sema が定義と組み合わせを断ってある）。
  if (Export && Import && !Definition && GO) {
    GV->setDLLStorageClass(llvm::GlobalValue::DLLExportStorageClass);
    nos::setAttribute(*GO, nos::ImportAttr, Import->getLibrary());
    return;
  }
  if (Definition && Export && !GV->hasLocalLinkage()) {
    GV->setDLLStorageClass(llvm::GlobalValue::DLLExportStorageClass);
    if (GO && D->hasAttr<NocturneGateAttr>())
      nos::setAttribute(*GO, nos::GateAttr);
  } else if (!Definition && Import && GO) {
    nos::setAttribute(*GO, nos::ImportAttr, Import->getLibrary());
    // 任意のインポートは番地が 0 になりうる：0 と比べる所を最適化が消さない
    // 連結にする。
    if (getNocturneMark<NocturneOptionalAttr>(*D)) {
      nos::setAttribute(*GO, nos::OptionalAttr);
      GO->setLinkage(llvm::GlobalValue::ExternalWeakLinkage);
    }
  } else if (!Definition && !Export && GO) {
    // 暗黙に宣言される置換可能な operator new / operator delete は、
    // ユーザー空間の他イメージでは既定で cxx.NLIB からインポートする。
    if (const auto *FD = dyn_cast<FunctionDecl>(D);
        FD && FD->isReplaceableGlobalAllocationFunction() &&
        importsRuntime(getLangOpts(), getCodeGenOpts(), *GO,
                       NocturneCxxLibrary))
      nos::setAttribute(*GO, nos::ImportAttr, NocturneCxxLibrary);
  }

  if (auto *F = dyn_cast<llvm::Function>(GV)) {
    const auto *FD = dyn_cast<FunctionDecl>(D);
    if (!FD)
      return;
    std::string Paths = pathConditions(*FD, Definition,
                                       getTarget().getTargetOpts().NocturnePaths);
    if (!Paths.empty())
      nos::setAttribute(*F, nos::PathsAttr, Paths);
    if (const auto *Assumes = FD->getAttr<NocturneAssumesAttr>();
        Assumes && Definition)
      nos::setAttribute(*F, nos::AssumesAttr, Assumes->getFeatures());
    return;
  }
  if (const auto *Table = D->getAttr<NocturneTableAttr>(); Table && GO &&
                                                            Definition)
    nos::setAttribute(*GO, nos::TableAttr, Table->getTable());
}

llvm::FunctionCallee CodeGenModule::CreateNocturneRuntimeFunction(
    QualType ReturnTy, ArrayRef<QualType> ArgTys, StringRef Name,
    StringRef Library, llvm::AttributeList ExtraAttrs) {
  llvm::FunctionCallee Callee =
      CreateRuntimeFunction(ReturnTy, ArgTys, Name, ExtraAttrs);
  auto *F = dyn_cast<llvm::Function>(Callee.getCallee());
  if (F && importsRuntime(getLangOpts(), getCodeGenOpts(), *F, Library))
    nos::setAttribute(*F, nos::ImportAttr, Library);
  return Callee;
}

llvm::GlobalVariable *
CodeGenModule::CreateNocturneRuntimeVariable(llvm::Type *Ty, StringRef Name,
                                             StringRef Library) {
  auto *GV = cast<llvm::GlobalVariable>(CreateRuntimeVariable(Ty, Name));
  if (importsRuntime(getLangOpts(), getCodeGenOpts(), *GV, Library))
    nos::setAttribute(*GV, nos::ImportAttr, Library);
  else
    GV->setDSOLocal(true);
  return GV;
}

//===----------------------------------------------------------------------===//
// 呼び出しの形の印
//===----------------------------------------------------------------------===//

namespace {
/// 呼び出しの形の印の bytes を書く（docs/nos.md の 3.5）。値は型の性質で、
/// どのレジスターで渡すかを入れない。
class ShapeWriter {
  const ASTContext &Context;
  std::string Bytes;

public:
  explicit ShapeWriter(const ASTContext &Context) : Context(Context) {}

  void word(uint64_t Word) {
    char Buffer[8];
    llvm::support::endian::write64le(Buffer, Word);
    Bytes.append(Buffer, sizeof(Buffer));
  }

  /// 値の型 Ty を書く。書けない型なら false。
  bool value(QualType Ty);

  StringRef bytes() const { return Bytes; }
};
} // namespace

bool ShapeWriter::value(QualType Ty) {
  Ty = Context.getCanonicalType(Ty).getUnqualifiedType();
  // 構造体の大きさと揃えは、_Atomic の型の物（大きさを 2 の冪に揃える）。
  QualType Stored = Ty;
  if (const auto *AT = Ty->getAs<AtomicType>())
    Ty = Context.getCanonicalType(AT->getValueType()).getUnqualifiedType();
  if (const auto *OBT = Ty->getAs<OverflowBehaviorType>())
    Ty = Context.getCanonicalType(OBT->getUnderlyingType())
             .getUnqualifiedType();
  if (const auto *ED = Ty->getAsEnumDecl()) {
    if (ED->getIntegerType().isNull())
      return false;
    Ty = Context.getCanonicalType(ED->getIntegerType()).getUnqualifiedType();
  }

  if (Ty->isVoidType()) {
    word(NOS_SHAPE_VAL_VOID);
    return true;
  }
  if (Ty->isBooleanType()) {
    word(NOS_SHAPE_VAL_BOOL);
    return true;
  }
  if (const auto *BIT = Ty->getAs<BitIntType>()) {
    word(BIT->isSigned() ? NOS_SHAPE_VAL_S_BITINT : NOS_SHAPE_VAL_U_BITINT);
    word(BIT->getNumBits());
    return true;
  }
  if (Ty->isIntegerType()) {
    bool Signed = Ty->isSignedIntegerType();
    switch (Context.getTypeSize(Ty)) {
    case 8:
      word(Signed ? NOS_SHAPE_VAL_S8 : NOS_SHAPE_VAL_U8);
      return true;
    case 16:
      word(Signed ? NOS_SHAPE_VAL_S16 : NOS_SHAPE_VAL_U16);
      return true;
    case 32:
      word(Signed ? NOS_SHAPE_VAL_S32 : NOS_SHAPE_VAL_U32);
      return true;
    case 64:
      word(NOS_SHAPE_VAL_I64);
      return true;
    case 128:
      word(NOS_SHAPE_VAL_I128);
      return true;
    default:
      return false;
    }
  }
  // ポインターの先の型は入れない。
  if (Ty->isPointerType() || Ty->isReferenceType() ||
      Ty->isBlockPointerType() || Ty->isObjCObjectPointerType() ||
      Ty->isNullPtrType()) {
    word(NOS_SHAPE_VAL_PTR);
    return true;
  }
  // データのメンバーへのポインターは int64_t（docs/nocturne-cxx-abi.md の 2.1）。
  if (Ty->isMemberDataPointerType()) {
    word(NOS_SHAPE_VAL_I64);
    return true;
  }
  if (Ty->isRealFloatingType()) {
    const llvm::fltSemantics &Semantics = Context.getFloatTypeSemantics(Ty);
    if (&Semantics == &llvm::APFloat::IEEEhalf())
      word(NOS_SHAPE_VAL_F16);
    else if (&Semantics == &llvm::APFloat::BFloat())
      word(NOS_SHAPE_VAL_BF16);
    else if (&Semantics == &llvm::APFloat::IEEEsingle())
      word(NOS_SHAPE_VAL_F32);
    else if (&Semantics == &llvm::APFloat::IEEEdouble())
      word(NOS_SHAPE_VAL_F64);
    else if (&Semantics == &llvm::APFloat::IEEEquad())
      word(NOS_SHAPE_VAL_F128);
    else
      return false;
    return true;
  }
  if (Ty->isVectorType() && Ty->isConstantSizeType()) {
    word(NOS_SHAPE_VAL_VEC);
    word(Context.getTypeSizeInChars(Ty).getQuantity());
    return true;
  }
  if ((Ty->isRecordType() || Ty->isAnyComplexType() ||
       Ty->isMemberFunctionPointerType()) &&
      !Stored->isIncompleteType() && Stored->isConstantSizeType()) {
    const RecordDecl *RD = Ty->getAsRecordDecl();
    if (RD && !RD->canPassInRegisters())
      word(NOS_SHAPE_VAL_AGG_OBJECT);
    else if (nocturne::containsInteger(Context, Ty))
      word(NOS_SHAPE_VAL_AGG_DATA);
    else
      word(NOS_SHAPE_VAL_AGG_FLOAT);
    word(Context.getTypeSizeInChars(Stored).getQuantity());
    word(Context.getTypeAlignInChars(Stored).getQuantity());
    return true;
  }
  return false;
}

/// 値が完全な型か（不完全な型の引数を持つ宣言は形を書けない）。
static bool isComplete(QualType Ty) {
  return Ty->isVoidType() || !Ty->isIncompleteType();
}

void CodeGenModule::setNocturneShape(llvm::Function *F,
                                     const CGFunctionInfo &Info,
                                     const Decl *D) {
  if (!getTriple().isOSNocturne() || F->isIntrinsic())
    return;
  const auto *FD = dyn_cast_or_null<FunctionDecl>(D);
  SourceLocation Loc = D ? D->getLocation() : SourceLocation();
  ASTContext &Context = getContext();

  // 形は名前のある引数だけを書く。データを持たない値は渡さないので数えない
  // （C、C++、Rust で同じ宣言の数え方が同じになる：native-abi の §0）。
  SmallVector<QualType, 8> Named;
  for (const CGFunctionInfoArgInfo &Arg :
       Info.arguments().take_front(Info.getNumRequiredArgs()))
    Named.push_back(useFirstFieldIfTransparentUnion(Arg.type));
  QualType Result = Info.getReturnType();

  // 引数の型の無い宣言（C23 より前の書き方）と、不完全な型を持つ宣言は形を
  // 書けない（docs/nos.md の 5.2：形の無い宣言は、同じ名前が一つなら結ぶ）。
  // 空の値の属性は、言語の前の段が作った宣言であることを残す。
  bool NoProto = FD && FD->getType()->isFunctionNoProtoType() &&
                 !FD->doesThisDeclarationHaveABody();
  if (NoProto || !isComplete(Result) || !llvm::all_of(Named, isComplete)) {
    F->addFnAttr(nos::ShapeAttr);
    return;
  }

  ShapeWriter Writer(Context);
  uint64_t Flags = 0;
  if (Info.isVariadic())
    Flags |= NOS_SHAPE_FN_VARIADIC;
  if (Info.getASTCallingConvention() == CC_Win64)
    Flags |= NOS_SHAPE_FN_UEFI;
  FunctionProtoType::ExtProtoInfo EPI;
  EPI.Variadic = Info.isVariadic();
  const auto *Prototype =
      Context.getFunctionType(Result, Named, EPI)->castAs<FunctionProtoType>();
  if (getTargetCodeGenInfo().getABIInfo().hasNocturneFormDependentValue(
          Prototype) &&
      isNocturneWideCode(FD))
    Flags |= NOS_SHAPE_FN_WIDE;
  Writer.word(NOS_SHAPE_FN);
  Writer.word(Flags);

  auto Write = [&](QualType Ty) {
    if (Writer.value(Ty))
      return true;
    getDiags().Report(Loc, diag::err_nocturne_shape_type) << Ty;
    return false;
  };
  bool NoResult = !Result->isVoidType() && nocturne::hasNoData(Context, Result);
  if (!Write(NoResult ? Context.VoidTy : Result))
    return;
  SmallVector<QualType, 8> Passed;
  for (QualType Ty : Named)
    if (!nocturne::hasNoData(Context, Ty) && Context.getTypeSize(Ty) != 0)
      Passed.push_back(Ty);
  Writer.word(Passed.size());
  for (QualType Ty : Passed)
    if (!Write(Ty))
      return;
  F->addFnAttr(nos::ShapeAttr, llvm::toHex(Writer.bytes(), /*LowerCase=*/true));
}

//===----------------------------------------------------------------------===//
// 関数の任意の道とモジュールの旗
//===----------------------------------------------------------------------===//

namespace {
/// 一つの道：条件、条件の機能で組んだ写し、基の道の表に書く入口。広いベクターの
/// 形で組む道の入口は、下限の形の値を広い形に直して写しへ移る包みである。
struct PathEntry {
  std::string Condition;
  llvm::Function *Path;
  llvm::Function *Entry;
  bool Wide;
};

/// 道を持つ関数：基と、条件ごとの道（照らす順）と、広いベクターの形の入口と
/// その道（照らす順）。
struct PathSet {
  llvm::Function *Base;
  SmallVector<PathEntry, 2> Paths;
  llvm::Function *WideEntry = nullptr;
  SmallVector<std::pair<std::string, llvm::Function *>, 2> WidePaths;
};
} // namespace

/// 下限の形のコードの関数の型 FT が、形で渡し方の違う値を持つか。
static bool hasFormDependentValue(const ABIInfo &ABI,
                                  const llvm::FunctionType *FT) {
  auto Dependent = [&](const llvm::Type *T) {
    return ABI.nocturneNarrowFormParts(T) != 0;
  };
  return Dependent(FT->getReturnType()) || llvm::any_of(FT->params(), Dependent);
}

/// 下限の形で渡す時の値の型：等しい部分（低い番地の部分が先）の組。組は一つの
/// 値なので、バックエンドは部分の全部をレジスターに置くか、アドレスで渡す
/// （native-abi の §0）。形で違わない値は、そのままの型。
static llvm::Type *narrowFormValue(const ABIInfo &ABI, llvm::Type *T) {
  unsigned Parts = ABI.nocturneNarrowFormParts(T);
  if (!Parts)
    return T;
  auto *VT = cast<llvm::FixedVectorType>(T);
  llvm::Type *Part = llvm::FixedVectorType::get(VT->getElementType(),
                                                VT->getNumElements() / Parts);
  return llvm::StructType::get(T->getContext(),
                               SmallVector<llvm::Type *, 4>(Parts, Part));
}

static llvm::FunctionType *narrowFormType(const ABIInfo &ABI,
                                          llvm::FunctionType *FT) {
  SmallVector<llvm::Type *, 8> Params;
  for (llvm::Type *T : FT->params())
    Params.push_back(narrowFormValue(ABI, T));
  return llvm::FunctionType::get(narrowFormValue(ABI, FT->getReturnType()),
                                 Params, FT->isVarArg());
}

/// 値 V を、下限の形の型 To（narrowFormValue）にする。
static llvm::Value *toNarrowForm(llvm::IRBuilderBase &B, llvm::Value *V,
                                 llvm::Type *To) {
  auto *Parts = dyn_cast<llvm::StructType>(To);
  if (!Parts || V->getType() == To)
    return V;
  unsigned Count =
      cast<llvm::FixedVectorType>(Parts->getElementType(0))->getNumElements();
  llvm::Value *Result = llvm::PoisonValue::get(To);
  for (unsigned I = 0, E = Parts->getNumElements(); I != E; ++I)
    Result = B.CreateInsertValue(
        Result,
        B.CreateShuffleVector(V, llvm::createSequentialMask(I * Count, Count, 0)),
        I);
  return Result;
}

/// 下限の形の値 V を、広いベクターの形の型 To にする。
static llvm::Value *fromNarrowForm(llvm::IRBuilderBase &B, llvm::Value *V,
                                   llvm::Type *To) {
  auto *Parts = dyn_cast<llvm::StructType>(V->getType());
  if (!Parts || V->getType() == To)
    return V;
  SmallVector<llvm::Value *, 4> Pieces;
  for (unsigned I = 0, E = Parts->getNumElements(); I != E; ++I)
    Pieces.push_back(B.CreateExtractValue(V, I));
  return llvm::concatenateVectors(B, Pieces);
}

/// 広いベクターの形のコードから、下限の形の関数を呼ぶ：形で違う値を部分の組に
/// して渡し、結果の組をつなぐ。
static void callInNarrowForm(const ABIInfo &ABI, llvm::CallBase *Call) {
  llvm::FunctionType *Wide = Call->getFunctionType();
  llvm::FunctionType *Narrow = narrowFormType(ABI, Wide);
  llvm::IRBuilder<> B(Call);
  SmallVector<llvm::Value *, 8> Args;
  for (auto [I, Arg] : llvm::enumerate(Call->args()))
    Args.push_back(I < Narrow->getNumParams()
                       ? toNarrowForm(B, Arg, Narrow->getParamType(I))
                       : Arg);
  SmallVector<llvm::OperandBundleDef, 1> Bundles;
  Call->getOperandBundlesAsDefs(Bundles);
  bool ResultDiffers = Narrow->getReturnType() != Wide->getReturnType();

  llvm::CallBase *New;
  llvm::Instruction *ResultAt;
  if (auto *Invoke = dyn_cast<llvm::InvokeInst>(Call)) {
    llvm::BasicBlock *Normal = Invoke->getNormalDest();
    if (ResultDiffers) {
      // 結果をつなぐ所を、例外の無い戻り先の前に置く。
      llvm::BasicBlock *Join = llvm::BasicBlock::Create(
          Call->getContext(), "narrow.ret", Call->getFunction(), Normal);
      Normal->replacePhiUsesWith(Invoke->getParent(), Join);
      llvm::UncondBrInst::Create(Normal, Join);
      Normal = Join;
    }
    New = B.CreateInvoke(Narrow, Call->getCalledOperand(), Normal,
                         Invoke->getUnwindDest(), Args, Bundles);
    ResultAt = &*Normal->getFirstInsertionPt();
  } else {
    auto *NewCall =
        B.CreateCall(Narrow, Call->getCalledOperand(), Args, Bundles);
    // 型が変わるので、musttail は保てない。
    llvm::CallInst::TailCallKind Kind =
        cast<llvm::CallInst>(Call)->getTailCallKind();
    NewCall->setTailCallKind(Kind == llvm::CallInst::TCK_MustTail
                                 ? llvm::CallInst::TCK_Tail
                                 : Kind);
    New = NewCall;
    ResultAt = Call;
  }
  New->setCallingConv(Call->getCallingConv());
  New->setAttributes(llvm::AttributeList::get(
      Call->getContext(), Call->getAttributes().getFnAttrs(),
      llvm::AttributeSet(), {}));
  New->setDebugLoc(Call->getDebugLoc());

  if (!Call->getType()->isVoidTy()) {
    llvm::IRBuilder<> R(ResultAt);
    Call->replaceAllUsesWith(fromNarrowForm(R, New, Wide->getReturnType()));
  }
  Call->eraseFromParent();
}

/// 下限の形の入口の、広いベクターの形の道の項：下限の形の値をつないで、広い形の
/// 写し Wide へ移る（native-abi の §0：avx512f を持つ x86-64 の CPU では、ymm
/// 二つを VINSERTF64X4 で zmm 一つにまとめる）。機能は写しと同じ。
static llvm::Function *makeNarrowAdapter(const ABIInfo &ABI,
                                         llvm::Function *Wide) {
  llvm::FunctionType *WT = Wide->getFunctionType();
  llvm::Function *Adapter = llvm::Function::Create(
      narrowFormType(ABI, WT), llvm::GlobalValue::InternalLinkage,
      Wide->getName() + ".nos_narrow", Wide->getParent());
  llvm::LLVMContext &Ctx = Wide->getContext();
  Adapter->addFnAttrs(
      llvm::AttrBuilder(Ctx, Wide->getAttributes().getFnAttrs()));
  for (StringRef Kind : {nos::ShapeAttr, nos::NameAttr, nos::AssumesAttr,
                         nos::GateAttr, nos::PathsAttr})
    Adapter->removeFnAttr(Kind);
  Adapter->setCallingConv(Wide->getCallingConv());
  Adapter->setDSOLocal(true);
  Adapter->setUnnamedAddr(llvm::GlobalValue::UnnamedAddr::Global);

  llvm::IRBuilder<> B(llvm::BasicBlock::Create(Ctx, "", Adapter));
  SmallVector<llvm::Value *, 8> Args;
  for (auto [Param, Type] : llvm::zip(Adapter->args(), WT->params()))
    Args.push_back(fromNarrowForm(B, &Param, Type));
  llvm::CallInst *Call = B.CreateCall(Wide, Args);
  Call->setCallingConv(Wide->getCallingConv());
  Call->setTailCall();
  if (WT->getReturnType()->isVoidTy())
    B.CreateRetVoid();
  else
    B.CreateRet(toNarrowForm(B, Call, Adapter->getReturnType()));
  return Adapter;
}

/// 呼び出しの形の印の bytes が関数の形か（docs/nos.md の 3.5）。
static bool isFunctionShape(StringRef Shape) {
  return Shape.size() >= 2 * sizeof(uint64_t) &&
         llvm::support::endian::read64le(Shape.data()) == NOS_SHAPE_FN;
}

/// 関数の形の旗の語（2 語目）。関数の形でなければ 0。
static uint64_t shapeFlags(StringRef Shape) {
  return isFunctionShape(Shape) ? llvm::support::endian::read64le(
                                      Shape.data() + sizeof(uint64_t))
                                : 0;
}

/// F の呼び出しの形の印の bytes。言語の前の段が付けた印か、IR の型から作る。
static std::string shapeBytes(const llvm::Function &F) {
  std::string Bytes;
  if (std::optional<StringRef> Hex = nos::getAttribute(F, nos::ShapeAttr)) {
    if (!llvm::tryGetFromHex(*Hex, Bytes))
      Bytes.clear();
    return Bytes;
  }
  return nos::encodeShape(F).value_or(std::string());
}

void CodeGenModule::emitNocturneModule() {
  if (!getTriple().isOSNocturne())
    return;
  llvm::Module &M = getModule();
  llvm::LLVMContext &Ctx = getLLVMContext();
  const ABIInfo &ABI = getTargetCodeGenInfo().getABIInfo();

  // libcall と中核のライブラリーの関数のインポート（clang-cli の 2.2）。
  if (StringRef Library = getCodeGenOpts().NocturneLibcallLibrary;
      !Library.empty() && getCodeGenOpts().NocturneImageName != Library)
    M.addModuleFlag(llvm::Module::Error, nos::LibcallImportsFlag,
                    llvm::MDString::get(Ctx, Library));

  // 印 table の定義は、どこからも指されない表の項で、旗 KEEP の物と同じく
  // 翻訳単位が残る時に残る（docs/nos.md の 5.1）。リンクの時の最適化（5.7）は、
  // @llvm.used の物を、残る翻訳単位の根にする。
  for (llvm::GlobalObject &GO : M.global_objects())
    if (!GO.isDeclaration() && nos::getAttribute(GO, nos::TableAttr) &&
        llvm::none_of(LLVMUsed, [&](const llvm::WeakTrackingVH &V) {
          return V == &GO;
        }))
      addUsedGlobal(&GO);

  // 翻訳単位で [[nocturne::import("<lib>")]] が宣言された extern "C" 関数の
  // (名前, ライブラリー) をメタデータに残す。組み込み関数や最適化で intrinsic へ
  // 下がって IR 宣言が消えた後、バックエンドが ExternalSymbol へ戻す時に
  // LibcallLibrary（core）ではなく正しいライブラリー（c 等）からインポートするため。
  {
    llvm::StringSet<> SeenImports;
    llvm::NamedMDNode *DeclaredMD = nullptr;
    auto Collect = [&](auto &Self, const DeclContext *DC) -> void {
      for (const Decl *D : DC->decls()) {
        if (const auto *LSD = dyn_cast<LinkageSpecDecl>(D)) {
          Self(Self, LSD);
          continue;
        }
        const auto *FD = dyn_cast<FunctionDecl>(D);
        if (!FD)
          continue;
        const FunctionDecl *Recent = FD->getMostRecentDecl();
        if (!Recent->isExternC() || Recent->isDefined())
          continue;
        const auto *Import = Recent->getAttr<NocturneImportAttr>();
        if (!Import || Import->getLibrary() == getCodeGenOpts().NocturneImageName)
          continue;
        StringRef SymName = Recent->getName();
        if (SymName.empty() || !SeenImports.insert(SymName).second)
          continue;
        if (!DeclaredMD)
          DeclaredMD = M.getOrInsertNamedMetadata(nos::DeclaredImportsMetadata);
        SmallVector<llvm::Metadata *, 3> Ops = {
            llvm::MDString::get(Ctx, SymName),
            llvm::MDString::get(Ctx, Import->getLibrary())};
        if (Recent->hasAttr<NocturneOptionalAttr>())
          Ops.push_back(llvm::MDString::get(Ctx, "optional"));
        DeclaredMD->addOperand(llvm::MDNode::get(Ctx, Ops));
      }
    };
    Collect(Collect, getContext().getTranslationUnitDecl());
  }

  // 広いベクターの形を使うコードを有効にする機能（Nocturne の名前と、その
  // LLVM の機能）。形を一つしか持たないターゲットでは空。
  StringRef WideFeature = ABI.nocturneWideFormFeature();
  std::vector<std::string> WideNeeds;
  if (!WideFeature.empty())
    getTarget().addNocturneFeatures(WideFeature, '+', WideNeeds);

  auto FeaturesOf = [&](const llvm::Function &F) {
    llvm::Attribute A = F.getFnAttribute("target-features");
    return A.isValid() ? A.getValueAsString().str()
                       : llvm::join(getTarget().getTargetOpts().Features, ",");
  };
  // 機能の並び（LLVM の名前）で組むコードが、広いベクターの形を使うか。
  auto WideCode = [&](StringRef FeatureString) {
    if (WideNeeds.empty())
      return false;
    std::vector<std::string> Features;
    for (StringRef Feature : llvm::split(FeatureString, ','))
      if (!Feature.empty())
        Features.push_back(Feature.str());
    llvm::StringMap<bool> Map;
    getTarget().initFeatureMap(Map, getDiags(), getTarget().getTargetOpts().CPU,
                               Features);
    return llvm::all_of(WideNeeds, [&](StringRef Need) {
      return Map.lookup(Need.drop_front());
    });
  };
  // 関数の呼び方の形。定義は組む機能から、宣言は形の印の旗から決まる。
  auto WideFunction = [&](const llvm::Function &F) {
    if (F.isDeclaration())
      return (shapeFlags(shapeBytes(F)) & NOS_SHAPE_FN_WIDE) != 0;
    return WideCode(FeaturesOf(F));
  };
  // Nocturne の機能の名前の並びを足した、F の機能の並び。
  auto WithFeatures = [&](const llvm::Function &F, StringRef Names) {
    std::vector<std::string> Added;
    getTarget().addNocturneFeatures(Names, '+', Added);
    std::string Features = FeaturesOf(F);
    for (const std::string &Feature : Added)
      Features += (Features.empty() ? "" : ",") + Feature;
    return Features;
  };
  auto DeclOf = [&](const llvm::Function &F) {
    GlobalDecl GD;
    if (lookupRepresentativeDecl(F.getName(), GD) && GD.getDecl())
      return GD;
    return GlobalDecl();
  };
  auto DeclLocation = [&](const llvm::Function &F) {
    GlobalDecl GD = DeclOf(F);
    return GD.getDecl() ? GD.getDecl()->getLocation() : SourceLocation();
  };
  // Base の写しを、機能の並び Features で組む局所の関数にする。番地は道の語
  // だけが持つので、前向きの CFI の識別子を持たない。
  auto CloneWith = [&](llvm::Function *Base, const Twine &Name,
                       StringRef Features, StringRef Tune) {
    llvm::ValueToValueMapTy Map;
    llvm::Function *Copy = llvm::CloneFunction(Base, Map);
    Copy->setName(Name);
    Copy->setLinkage(llvm::GlobalValue::InternalLinkage);
    Copy->setDLLStorageClass(llvm::GlobalValue::DefaultStorageClass);
    Copy->setVisibility(llvm::GlobalValue::DefaultVisibility);
    Copy->setComdat(nullptr);
    Copy->setMetadata(llvm::LLVMContext::MD_kcfi_type, nullptr);
    for (StringRef Kind : {nos::GateAttr, nos::AssumesAttr, nos::PathsAttr})
      Copy->removeFnAttr(Kind);
    Copy->addFnAttr("target-features", Features);
    if (!Tune.empty())
      Copy->addFnAttr("tune-cpu", Tune);
    return Copy;
  };

  // 常に展開する関数は、呼ぶ関数の道ごとの写しへ展開されて、自分の道を持たない。
  SmallVector<PathSet, 4> Sets;
  for (llvm::Function &F : M) {
    if (F.isDeclaration() || nos::getPaths(F).empty())
      continue;
    if (F.hasFnAttribute(llvm::Attribute::AlwaysInline)) {
      F.removeFnAttr(nos::PathsAttr);
      continue;
    }
    Sets.push_back({&F, {}, nullptr, {}});
  }

  // 道ごとに、基の本体を、条件の機能を有効にして組む写しにする。
  llvm::DenseMap<const llvm::Function *, const PathSet *> SetOf;
  llvm::DenseMap<const llvm::Function *, std::pair<const PathSet *, unsigned>>
      PathOf;
  for (PathSet &Set : Sets) {
    llvm::Function *Base = Set.Base;
    bool FormDependent = !WideFunction(*Base) &&
                         hasFormDependentValue(ABI, Base->getFunctionType());
    unsigned Index = 0;
    for (StringRef Condition :
         llvm::split(nos::getPaths(*Base), nos::PathSeparator)) {
      nos::Condition Parsed;
      if (nos::parseCondition(Condition, Parsed))
        continue; // Sema と driver が断ってある。
      std::string Features =
          WithFeatures(*Base, llvm::join(Parsed.Features, ","));
      llvm::Function *Path =
          CloneWith(Base, Base->getName() + ".nos_path." + Twine(++Index),
                    Features, Parsed.Tune);
      bool Wide = FormDependent && WideCode(Features);
      Set.Paths.push_back({Condition.str(), Path, Path, Wide});
    }

    // 広いベクターの形で組む道を持つ関数は、形ごとに入口を持つ（native-abi の
    // §0「呼び方の形」）。広い形の入口は、基と同じ名前で、形の印に WIDE を持ち、
    // 広い形の機能だけを足して組んだ写しを下限の道にし（条件がその機能だけの道
    // があれば、その写しを使う）、ほかの広い道をその道にする。下限の形の入口の
    // 広い道の項は、値を広い形に直して広い道へ移る包みにする。
    if (llvm::any_of(Set.Paths, [](const PathEntry &P) { return P.Wide; })) {
      std::string Shape = shapeBytes(*Base);
      if (!isFunctionShape(Shape)) {
        getDiags().Report(DeclLocation(*Base), diag::err_nocturne_wide_shape)
            << Base->getName();
      } else {
        llvm::support::endian::write64le(Shape.data() + sizeof(uint64_t),
                                         shapeFlags(Shape) | NOS_SHAPE_FN_WIDE);
        auto Own = llvm::find_if(Set.Paths, [&](const PathEntry &P) {
          return P.Condition == WideFeature;
        });
        llvm::Function *Entry =
            Own != Set.Paths.end()
                ? Own->Path
                : CloneWith(Base, "", WithFeatures(*Base, WideFeature), "");
        Entry->setName(Base->getName() + ".nos_wide");
        Entry->setLinkage(Base->getLinkage());
        Entry->setVisibility(Base->getVisibility());
        Entry->setDLLStorageClass(Base->getDLLStorageClass());
        Entry->setDSOLocal(Base->isDSOLocal());
        if (std::optional<StringRef> Gate =
                nos::getAttribute(*Base, nos::GateAttr))
          Entry->addFnAttr(nos::GateAttr, *Gate);
        Entry->addFnAttr(nos::NameAttr, Base->getName());
        Entry->addFnAttr(nos::ShapeAttr,
                         llvm::toHex(Shape, /*LowerCase=*/true));
        Entry->addFnAttr(nos::AssumesAttr, WideFeature);
        // 広い形の入口の番地は、その形で呼ぶコードが取る。
        if (Base->getMetadata(llvm::LLVMContext::MD_kcfi_type))
          if (GlobalDecl GD = DeclOf(*Base); GD.getDecl())
            setKCFIType(Entry, CreateKCFITypeId(GD, /*WideCode=*/true));
        Set.WideEntry = Entry;
        for (PathEntry &P : Set.Paths) {
          if (!P.Wide)
            continue;
          if (P.Path != Entry)
            Set.WidePaths.push_back({P.Condition, P.Path});
          P.Entry = makeNarrowAdapter(ABI, P.Path);
        }
      }
    }
    SetOf[Base] = &Set;
    for (auto [I, P] : llvm::enumerate(Set.Paths))
      PathOf[P.Path] = {&Set, unsigned(I)};
  }

  // 呼び出しの先。同じ並びの道どうしは、語を通らずに、同じ番目の道を直に呼ぶ。
  // 広いベクターの形のコードは、広い形の入口を持つ関数をその入口で、下限の形の
  // 関数を下限の形で呼ぶ。下限の形のコードは、広い形の関数を呼べない（§0）。
  SmallVector<llvm::CallBase *, 8> NarrowCalls;
  for (llvm::Function &F : M) {
    if (F.isDeclaration())
      continue;
    bool CallerWide = WideFunction(F);
    auto Caller = PathOf.find(&F);
    for (llvm::Instruction &Inst : llvm::instructions(F)) {
      auto *Call = dyn_cast<llvm::CallBase>(&Inst);
      llvm::Function *Callee = Call ? Call->getCalledFunction() : nullptr;
      if (!Callee || Callee->isIntrinsic())
        continue;
      if (Caller != PathOf.end()) {
        auto [CallerSet, I] = Caller->second;
        auto It = SetOf.find(Callee);
        if (It != SetOf.end() &&
            nos::getPaths(*Callee) == nos::getPaths(*CallerSet->Base) &&
            I < It->second->Paths.size()) {
          Call->setCalledFunction(It->second->Paths[I].Path);
          continue;
        }
      }
      if (WideNeeds.empty() ||
          !hasFormDependentValue(ABI, Call->getFunctionType()) ||
          CallerWide == WideFunction(*Callee))
        continue;
      if (!CallerWide) {
        getDiags().Report(DeclLocation(F), diag::err_nocturne_wide_callee)
            << Callee->getName();
        continue;
      }
      if (auto It = SetOf.find(Callee);
          It != SetOf.end() && It->second->WideEntry)
        Call->setCalledFunction(It->second->WideEntry);
      else
        NarrowCalls.push_back(Call);
    }
  }
  for (llvm::CallBase *Call : NarrowCalls)
    callInNarrowForm(ABI, Call);

  // 道の表（llvm/IR/NOSAttributes.h の PathsMetadata）。入口と道は、番地を
  // 取られる関数として最適化から守る（読み込みの時に語から呼ばれる）。
  if (Sets.empty())
    return;
  llvm::NamedMDNode *Table = M.getOrInsertNamedMetadata(nos::PathsMetadata);
  auto AddPath = [&](llvm::Function *Base, llvm::Function *Path,
                     StringRef Condition) {
    addCompilerUsedGlobal(Path);
    Table->addOperand(llvm::MDNode::get(
        Ctx, {llvm::ValueAsMetadata::get(Base), llvm::ValueAsMetadata::get(Path),
              llvm::MDString::get(Ctx, Condition)}));
  };
  for (const PathSet &Set : Sets) {
    addCompilerUsedGlobal(Set.Base);
    for (const PathEntry &P : Set.Paths)
      AddPath(Set.Base, P.Entry, P.Condition);
    if (!Set.WideEntry)
      continue;
    addCompilerUsedGlobal(Set.WideEntry);
    for (const auto &[Condition, Path] : Set.WidePaths)
      AddPath(Set.WideEntry, Path, Condition);
  }
}
