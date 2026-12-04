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
#include "llvm/BinaryFormat/NOSCondition.h"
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
    if (D->hasAttr<NocturneOptionalAttr>())
      nos::setAttribute(*GO, nos::OptionalAttr);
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
  // 自分のイメージが定義する物は、インポートにしない。
  auto *F = dyn_cast<llvm::Function>(Callee.getCallee());
  if (F && F->isDeclaration() && getCodeGenOpts().NocturneLibcallImports &&
      Library != getCodeGenOpts().NocturneImageName)
    nos::setAttribute(*F, nos::ImportAttr, Library);
  return Callee;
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
  if (getTargetCodeGenInfo().getABIInfo().usesNocturneWideVectorForm(Prototype,
                                                                     FD))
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
/// 道を持つ関数：基と、条件ごとの道の関数（照らす順）。
struct PathSet {
  llvm::Function *Base;
  SmallVector<std::pair<std::string, llvm::Function *>, 2> Paths;
};
} // namespace

/// F の IR の型が、33〜64 byte の浮動小数の集まりを持つか（下限の形と広い
/// ベクターの形で渡し方が違う：native-abi の §0「呼び方の形」）。avx512f の無い
/// 関数の 256 bit より広いベクターは、その集まりだけである（512 bit のベクターの
/// 型は avx512f の関数でだけ書ける）。
static bool hasFormDependentValue(const llvm::FunctionType *Type) {
  auto Wide = [](const llvm::Type *T) {
    const auto *VT = dyn_cast<llvm::FixedVectorType>(T);
    return VT && VT->getPrimitiveSizeInBits().getFixedValue() > 256;
  };
  return Wide(Type->getReturnType()) || llvm::any_of(Type->params(), Wide);
}

void CodeGenModule::emitNocturneModule() {
  if (!getTriple().isOSNocturne())
    return;
  llvm::Module &M = getModule();
  llvm::LLVMContext &Ctx = getLLVMContext();

  // libcall と中核のライブラリーの関数のインポート（clang-cli の 2.2）。
  if (getCodeGenOpts().NocturneLibcallImports &&
      getCodeGenOpts().NocturneImageName != nos::CoreLibrary)
    M.addModuleFlag(llvm::Module::Error, nos::LibcallImportsFlag,
                    llvm::MDString::get(Ctx, nos::CoreLibrary));

  SmallVector<PathSet, 4> Sets;
  for (llvm::Function &F : M)
    if (!F.isDeclaration() && !nos::getPaths(F).empty())
      Sets.push_back({&F, {}});
  if (Sets.empty())
    return;

  // 関数 F が avx512f を有効にして組むか。
  auto UsesAVX512F = [&](StringRef FeatureString) {
    std::vector<std::string> Features;
    for (StringRef Feature : llvm::split(FeatureString, ','))
      if (!Feature.empty())
        Features.push_back(Feature.str());
    llvm::StringMap<bool> Map;
    getTarget().initFeatureMap(Map, getDiags(), getTarget().getTargetOpts().CPU,
                               Features);
    return Map.lookup("avx512f");
  };
  auto DeclLocation = [&](const llvm::Function &F) {
    GlobalDecl GD;
    if (lookupRepresentativeDecl(F.getName(), GD) && GD.getDecl())
      return GD.getDecl()->getLocation();
    return SourceLocation();
  };

  // 道ごとに、基の本体を、条件の機能を有効にして組む写しにする。
  llvm::DenseMap<const llvm::Function *, const PathSet *> SetOf;
  for (PathSet &Set : Sets) {
    llvm::Function *Base = Set.Base;
    llvm::Attribute BaseAttr = Base->getFnAttribute("target-features");
    std::string BaseFeatures =
        BaseAttr.isValid() ? BaseAttr.getValueAsString().str()
                           : llvm::join(getTarget().getTargetOpts().Features, ",");
    bool BaseWide = UsesAVX512F(BaseFeatures);
    unsigned Index = 0;
    for (StringRef Condition :
         llvm::split(nos::getPaths(*Base), nos::PathSeparator)) {
      nos::Condition Parsed;
      if (nos::parseCondition(Condition, Parsed))
        continue; // Sema と driver が断ってある。
      std::vector<std::string> Added;
      getTarget().addNocturneFeatures(llvm::join(Parsed.Features, ","), '+',
                                      Added);
      std::string Features = BaseFeatures;
      for (const std::string &Feature : Added)
        Features += (Features.empty() ? "" : ",") + Feature;

      if (!BaseWide && UsesAVX512F(Features) &&
          hasFormDependentValue(Base->getFunctionType())) {
        getDiags().Report(DeclLocation(*Base), diag::err_nocturne_wide_entry)
            << Base->getName() << Condition;
        continue;
      }

      llvm::ValueToValueMapTy Map;
      llvm::Function *Path = llvm::CloneFunction(Base, Map);
      Path->setName(Base->getName() + ".nos_path." + Twine(++Index));
      Path->setLinkage(llvm::GlobalValue::InternalLinkage);
      Path->setDLLStorageClass(llvm::GlobalValue::DefaultStorageClass);
      Path->setVisibility(llvm::GlobalValue::DefaultVisibility);
      Path->setComdat(nullptr);
      for (StringRef Kind : {nos::GateAttr, nos::AssumesAttr})
        Path->removeFnAttr(Kind);
      Path->addFnAttr("target-features", Features);
      if (!Parsed.Tune.empty())
        Path->addFnAttr("tune-cpu", Parsed.Tune);
      Set.Paths.push_back({Condition.str(), Path});
    }
    SetOf[Base] = &Set;
  }

  // 同じ並びの道どうしは、語を通らずに、同じ番目の道を直に呼ぶ。広いベクター
  // の形で組む道から、下限の形の関数を呼ぶことはできない。
  for (const PathSet &Caller : Sets) {
    for (unsigned I = 0; I != Caller.Paths.size(); ++I) {
      llvm::Function *Path = Caller.Paths[I].second;
      bool PathWide =
          UsesAVX512F(Path->getFnAttribute("target-features").getValueAsString());
      for (llvm::Instruction &Inst : llvm::instructions(*Path)) {
        auto *Call = dyn_cast<llvm::CallBase>(&Inst);
        llvm::Function *Callee =
            Call ? Call->getCalledFunction() : nullptr;
        if (!Callee)
          continue;
        auto It = SetOf.find(Callee);
        if (It != SetOf.end() &&
            nos::getPaths(*Callee) == nos::getPaths(*Caller.Base) &&
            I < It->second->Paths.size()) {
          Call->setCalledFunction(It->second->Paths[I].second);
          continue;
        }
        if (!hasFormDependentValue(Callee->getFunctionType()))
          continue;
        llvm::Attribute CalleeFeatures =
            Callee->getFnAttribute("target-features");
        bool CalleeWide =
            CalleeFeatures.isValid()
                ? UsesAVX512F(CalleeFeatures.getValueAsString())
                : getTarget().hasFeature("avx512f");
        if (CalleeWide != PathWide)
          getDiags().Report(DeclLocation(*Caller.Base),
                            diag::err_nocturne_wide_entry)
              << Callee->getName() << Caller.Paths[I].first;
      }
    }
  }

  // 道の表（llvm/IR/NOSAttributes.h の PathsMetadata）。基と道は、番地を取ら
  // れる関数として最適化から守る（読み込みの時に語から呼ばれる）。
  llvm::NamedMDNode *Table = M.getOrInsertNamedMetadata(nos::PathsMetadata);
  for (const PathSet &Set : Sets) {
    addCompilerUsedGlobal(Set.Base);
    for (const auto &[Condition, Path] : Set.Paths) {
      addCompilerUsedGlobal(Path);
      Table->addOperand(llvm::MDNode::get(
          Ctx, {llvm::ValueAsMetadata::get(Set.Base),
                llvm::ValueAsMetadata::get(Path),
                llvm::MDString::get(Ctx, Condition)}));
    }
  }
}
