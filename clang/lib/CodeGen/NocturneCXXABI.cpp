//===--- NocturneCXXABI.cpp - Emit LLVM Code for Nocturne C++ ABI ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Native 64-bit Nocturne C++ ABI CodeGen implementation
// (docs/nocturne-cxx-abi.md).
//
//===----------------------------------------------------------------------===//

#include "CGCXXABI.h"
#include "CGCleanup.h"
#include "CGDebugInfo.h"
#include "CGVTables.h"
#include "CodeGenFunction.h"
#include "CodeGenModule.h"
#include "TargetInfo.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/CXXInheritance.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/Mangle.h"
#include "clang/AST/RecordLayout.h"
#include "clang/AST/StmtCXX.h"
#include "clang/AST/Type.h"
#include "clang/AST/VTableBuilder.h"
#include "clang/Basic/CodeGenOptions.h"
#include "clang/Basic/Linkage.h"
#include "clang/Basic/Thunk.h"
#include "clang/CodeGen/CGFunctionInfo.h"
#include "clang/CodeGen/ConstantInitBuilder.h"
#include "llvm/ADT/APInt.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/IR/Attributes.h"
#include "llvm/IR/ConstantRange.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/GlobalValue.h"
#include "llvm/IR/GlobalVariable.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Intrinsics.h"
#include "llvm/IR/Type.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/Transforms/Utils/KCFIHash.h"
#include <algorithm>
#include <cstdint>
#include <utility>

using namespace clang;
using namespace CodeGen;

namespace {

// Destructor mode values for unified destructor (docs/nocturne-cxx-abi.md §1.2).
enum NocturneDtorMode : uint64_t {
  N_CXX_DTOR_SUBOBJECT = 0,
  N_CXX_DTOR_COMPLETE = 1,
  N_CXX_DTOR_DELETE = 2,
};

// Fixed negative byte offsets from vptr = &methods[0]
// (docs/nocturne-cxx-abi.md §3.2).
static constexpr int64_t VTableOffsetToTopByteOffset = -16;
static constexpr int64_t VTableTypeRelByteOffset = -8;

// Nocturne RTTI constants (docs/nocturne-cxx-abi.md §4).
enum NocturneTypeKind : uint64_t {
  N_CXX_TYPE_SCALAR = 1,
  N_CXX_TYPE_ARRAY = 2,
  N_CXX_TYPE_FUNCTION = 3,
  N_CXX_TYPE_ENUM = 4,
  N_CXX_TYPE_RECORD = 5,
  N_CXX_TYPE_POINTER = 6,
  N_CXX_TYPE_MEMBER_PTR = 7,
};

enum NocturneTypeFlags : uint64_t {
  N_CXX_TYPE_INTERNAL = 1ULL << 0,
  N_CXX_TYPE_CONST = 1ULL << 1,
  N_CXX_TYPE_VOLATILE = 1ULL << 2,
  N_CXX_TYPE_RESTRICT = 1ULL << 3,
  N_CXX_TYPE_NOEXCEPT = 1ULL << 5,
  N_CXX_TYPE_DIAMOND = 1ULL << 6,
};

enum NocturneBaseFlags : uint64_t {
  N_CXX_BASE_VIRTUAL = 1ULL << 0,
  N_CXX_BASE_PUBLIC = 1ULL << 1,
};

// Nocturne runtime panic / standard error codes (docs/nocturne-cxx-abi.md §7).
enum NocturnePanicReason : uint64_t {
  N_CXX_PANIC_TERMINATE = 1,
  N_CXX_PANIC_PURE_VIRTUAL = 2,
  N_CXX_PANIC_DELETED_VIRTUAL = 3,
  N_CXX_PANIC_BAD_CAST = 4,
  N_CXX_PANIC_BAD_TYPEID = 5,
  N_CXX_PANIC_BAD_ARRAY_LEN = 6,
};

/// 64-bit FNV-1a hash of a canonical UTF-8 type name (excluding trailing NUL).
static uint64_t fnv1a64(StringRef S) {
  uint64_t Hash = 14695981039346656037ULL;
  for (unsigned char C : S) {
    Hash ^= C;
    Hash *= 1099511628211ULL;
  }
  return Hash;
}

/// Returns true if RD has any virtual bases or any repeated (diamond) bases.
static bool hasVirtualOrRepeatedBases(const CXXRecordDecl *RD) {
  if (RD->getNumVBases() > 0)
    return true;
  llvm::SmallPtrSet<const CXXRecordDecl *, 16> Seen;
  auto Visit = [&](auto &Self, const CXXRecordDecl *Cur) -> bool {
    for (const CXXBaseSpecifier &Base : Cur->bases()) {
      if (Base.isVirtual())
        return true;
      const CXXRecordDecl *BaseRD =
          Base.getType()->getAsCXXRecordDecl()->getCanonicalDecl();
      if (!Seen.insert(BaseRD).second)
        return true;
      if (Self(Self, BaseRD))
        return true;
    }
    return false;
  };
  return Visit(Visit, RD);
}

/// Returns true if the unified destructor takes the hidden `uint64_t mode`
/// parameter (docs/nocturne-cxx-abi.md §1.2).
static bool hasDestructorModeParam(const CXXDestructorDecl *DD) {
  return DD->isVirtual() || DD->getParent()->getNumVBases() > 0;
}

//===----------------------------------------------------------------------===//
// Nocturne Runtime Function Declarations (docs/nocturne-cxx-abi.md §7)
//===----------------------------------------------------------------------===//

/// 実行時の関数の属性 NoUnwind。
static llvm::AttributeList noUnwind(CodeGenModule &CGM) {
  return llvm::AttributeList::get(CGM.getLLVMContext(),
                                  llvm::AttributeList::FunctionIndex,
                                  llvm::Attribute::NoUnwind);
}

static QualType uint64Type(CodeGenModule &CGM) {
  return CGM.getContext().getIntTypeForBitwidth(64, /*Signed=*/false);
}

static llvm::FunctionCallee getExcPrepareFn(CodeGenModule &CGM) {
  // void *n_exc_prepare(uint64_t payload_bytes, const struct n_cxx_type *type,
  //                     void (*dtor)(void *));
  ASTContext &Ctx = CGM.getContext();
  return CGM.CreateNocturneRuntimeFunction(
      Ctx.VoidPtrTy, {uint64Type(CGM), Ctx.VoidPtrTy, Ctx.VoidPtrTy},
      "n_exc_prepare", CodeGenModule::NocturneCxxLibrary, noUnwind(CGM));
}

static llvm::FunctionCallee getExcRaiseFn(CodeGenModule &CGM) {
  // [[noreturn]] void n_exc_raise(void *payload);
  ASTContext &Ctx = CGM.getContext();
  return CGM.CreateNocturneRuntimeFunction(Ctx.VoidTy, {Ctx.VoidPtrTy},
                                           "n_exc_raise",
                                           CodeGenModule::NocturneCxxLibrary);
}

static llvm::FunctionCallee getExcEnterFn(CodeGenModule &CGM) {
  // void *n_exc_enter(struct n_unwind_exception *ex, uint64_t mode);
  ASTContext &Ctx = CGM.getContext();
  return CGM.CreateNocturneRuntimeFunction(
      Ctx.VoidPtrTy, {Ctx.VoidPtrTy, uint64Type(CGM)}, "n_exc_enter",
      CodeGenModule::NocturneCxxLibrary, noUnwind(CGM));
}

static llvm::FunctionCallee getExcLeaveFn(CodeGenModule &CGM) {
  // void n_exc_leave(void);
  return CGM.CreateNocturneRuntimeFunction(CGM.getContext().VoidTy, {},
                                           "n_exc_leave",
                                           CodeGenModule::NocturneCxxLibrary);
}

static llvm::FunctionCallee getPanicFn(CodeGenModule &CGM) {
  // [[noreturn]] void n_cxx_panic(uint64_t reason);
  return CGM.CreateNocturneRuntimeFunction(CGM.getContext().VoidTy,
                                           {uint64Type(CGM)}, "n_cxx_panic",
                                           CodeGenModule::NocturneCxxLibrary);
}

// Nocturne dynamic_cast static offset hints (docs/nocturne-cxx-abi.md §7).
enum NocturneCastHint : int64_t {
  N_CXX_CAST_UNKNOWN = -1,
  N_CXX_CAST_NOT_PUBLIC_BASE = -2,
};

/// Compute known_offset hint for n_cxx_cast(obj, src, dst, known_offset):
///   -2 (N_CXX_CAST_NOT_PUBLIC_BASE): SrcRD is not a public base of DstRD.
///   >= 0: SrcRD is a unique public non-virtual base of DstRD at this byte offset.
///   -1 (N_CXX_CAST_UNKNOWN): virtual base, multiple public bases, or unknown.
static int64_t computeNocturneCastHint(ASTContext &Ctx,
                                       const CXXRecordDecl *SrcRD,
                                       const CXXRecordDecl *DstRD) {
  if (!SrcRD || !DstRD || !DstRD->hasDefinition())
    return N_CXX_CAST_UNKNOWN;

  if (SrcRD->getCanonicalDecl() == DstRD->getCanonicalDecl())
    return 0;

  CXXBasePaths Paths(/*FindAmbiguities=*/true, /*RecordPaths=*/true,
                     /*DetectVirtual=*/false);
  if (!DstRD->isDerivedFrom(SrcRD, Paths))
    return N_CXX_CAST_NOT_PUBLIC_BASE;

  unsigned NumPublicPaths = 0;
  CharUnits Offset = CharUnits::Zero();

  for (const CXXBasePath &Path : Paths) {
    if (Path.Access != AS_public)
      continue;

    ++NumPublicPaths;
    if (NumPublicPaths > 1)
      return N_CXX_CAST_UNKNOWN;

    for (const CXXBasePathElement &Elem : Path) {
      if (Elem.Base->isVirtual())
        return N_CXX_CAST_UNKNOWN;
      const ASTRecordLayout &Layout = Ctx.getASTRecordLayout(Elem.Class);
      Offset +=
          Layout.getBaseClassOffset(Elem.Base->getType()->getAsCXXRecordDecl());
    }
  }

  if (NumPublicPaths == 0)
    return N_CXX_CAST_NOT_PUBLIC_BASE;

  return Offset.getQuantity();
}

static llvm::FunctionCallee getCastFn(CodeGenModule &CGM) {
  // void *n_cxx_cast(const void *obj, const struct n_cxx_type *src,
  //                  const struct n_cxx_type *dst, int64_t known_offset);
  ASTContext &Ctx = CGM.getContext();
  llvm::AttrBuilder FuncAttrs(CGM.getLLVMContext());
  FuncAttrs.addAttribute(llvm::Attribute::NoUnwind);
  FuncAttrs.addAttribute(llvm::Attribute::WillReturn);
  FuncAttrs.addMemoryAttr(llvm::MemoryEffects::readOnly());
  llvm::AttributeList Attrs = llvm::AttributeList::get(
      CGM.getLLVMContext(), llvm::AttributeList::FunctionIndex, FuncAttrs);
  return CGM.CreateNocturneRuntimeFunction(
      Ctx.VoidPtrTy,
      {Ctx.VoidPtrTy, Ctx.VoidPtrTy, Ctx.VoidPtrTy,
       Ctx.getIntTypeForBitwidth(64, /*Signed=*/true)},
      "n_cxx_cast", CodeGenModule::NocturneCxxLibrary, Attrs);
}

static llvm::FunctionCallee getOnceEnterFn(CodeGenModule &CGM) {
  // uint64_t n_once_enter(uint64_t *gate);
  return CGM.CreateNocturneRuntimeFunction(
      uint64Type(CGM), {CGM.getContext().VoidPtrTy}, "n_once_enter",
      CodeGenModule::NocturneCxxLibrary, noUnwind(CGM));
}

static llvm::FunctionCallee getOnceLeaveFn(CodeGenModule &CGM) {
  // void n_once_leave(uint64_t *gate, uint64_t succeeded);
  ASTContext &Ctx = CGM.getContext();
  return CGM.CreateNocturneRuntimeFunction(
      Ctx.VoidTy, {Ctx.VoidPtrTy, uint64Type(CGM)}, "n_once_leave",
      CodeGenModule::NocturneCxxLibrary, noUnwind(CGM));
}

/// Cleanup that calls n_exc_leave() on catch scope exit.
struct CallExcLeave final : EHScopeStack::Cleanup {
  bool MightThrow;
  explicit CallExcLeave(bool MightThrow) : MightThrow(MightThrow) {}

  void Emit(CodeGenFunction &CGF, Flags flags) override {
    if (!MightThrow) {
      CGF.EmitNounwindRuntimeCall(getExcLeaveFn(CGF.CGM));
      return;
    }
    CGF.EmitRuntimeCallOrInvoke(getExcLeaveFn(CGF.CGM));
  }
};

/// EH cleanup that aborts a static local initialization gate if init throws.
struct CallOnceAbort final : EHScopeStack::Cleanup {
  llvm::GlobalVariable *Gate;
  explicit CallOnceAbort(llvm::GlobalVariable *Gate) : Gate(Gate) {}

  void Emit(CodeGenFunction &CGF, Flags flags) override {
    llvm::Value *Args[] = {Gate, llvm::ConstantInt::get(CGF.CGM.Int64Ty, 0)};
    CGF.EmitNounwindRuntimeCall(getOnceLeaveFn(CGF.CGM), Args);
  }
};

static llvm::Value *callExcEnter(CodeGenFunction &CGF, llvm::Value *Exn,
                                 bool LeaveMightThrow) {
  llvm::Value *Args[] = {Exn, llvm::ConstantInt::get(CGF.CGM.Int64Ty, 0)};
  llvm::CallInst *Call =
      CGF.EmitNounwindRuntimeCall(getExcEnterFn(CGF.CGM), Args);
  CGF.EHStack.pushCleanup<CallExcLeave>(
      NormalAndEHCleanup,
      LeaveMightThrow && !CGF.CGM.getLangOpts().AssumeNothrowExceptionDtor);
  return Call;
}

static void initCatchParam(CodeGenFunction &CGF, const VarDecl &CatchParam,
                           Address ParamAddr, SourceLocation Loc) {
  llvm::Value *Exn = CGF.getExceptionFromSlot();
  CanQualType CatchType =
      CGF.CGM.getContext().getCanonicalType(CatchParam.getType());
  llvm::Type *LLVMCatchTy = CGF.ConvertTypeForMem(CatchType);

  // Catch by reference.
  if (isa<ReferenceType>(CatchType)) {
    QualType CaughtType = cast<ReferenceType>(CatchType)->getPointeeType();
    bool LeaveMightThrow = CaughtType->isRecordType();
    llvm::Value *AdjustedExn = callExcEnter(CGF, Exn, LeaveMightThrow);

    // When catching a pointer by reference (e.g. `catch (Base *&p)`),
    // n_exc_enter returns the adjusted pointer value directly, so store it in
    // a temporary slot and bind the reference to that slot.
    if (isa<PointerType>(CaughtType)) {
      llvm::Type *PtrTy = CGF.ConvertTypeForMem(CaughtType);
      Address ExnPtrTmp =
          CGF.CreateTempAlloca(PtrTy, CGF.getPointerAlign(), "exn.byref.tmp");
      llvm::Value *Casted = CGF.Builder.CreateBitCast(AdjustedExn, PtrTy);
      CGF.Builder.CreateStore(Casted, ExnPtrTmp);
      AdjustedExn = ExnPtrTmp.emitRawPointer(CGF);
    }

    llvm::Value *ExnCast =
        CGF.Builder.CreateBitCast(AdjustedExn, LLVMCatchTy, "exn.byref");
    CGF.Builder.CreateStore(ExnCast, ParamAddr);
    return;
  }

  // Catch by value: scalars, pointers, complexes.
  TypeEvaluationKind TEK = CGF.getEvaluationKind(CatchType);
  if (TEK != TEK_Aggregate) {
    llvm::Value *AdjustedExn = callExcEnter(CGF, Exn, /*LeaveMightThrow=*/false);

    // catch (std::nullptr_t) の値は空のポインターで、例外のオブジェクトの番地
    // ではない（docs/nocturne-cxx-abi.md の 7.1）。
    if (CatchType->isNullPtrType()) {
      CGF.Builder.CreateStore(llvm::Constant::getNullValue(LLVMCatchTy),
                              ParamAddr);
      return;
    }

    if (CatchType->hasPointerRepresentation()) {
      llvm::Value *CastExn =
          CGF.Builder.CreateBitCast(AdjustedExn, LLVMCatchTy, "exn.casted");
      CGF.Builder.CreateStore(CastExn, ParamAddr);
      return;
    }

    LValue SrcLV = CGF.MakeNaturalAlignAddrLValue(AdjustedExn, CatchType);
    LValue DestLV = CGF.MakeAddrLValue(ParamAddr, CatchType);
    switch (TEK) {
    case TEK_Complex:
      CGF.EmitStoreOfComplex(CGF.EmitLoadOfComplex(SrcLV, Loc), DestLV,
                             /*isInit=*/true);
      return;
    case TEK_Scalar: {
      llvm::Value *ExnVal = CGF.EmitLoadOfScalar(SrcLV, Loc);
      CGF.EmitStoreOfScalar(ExnVal, DestLV, /*isInit=*/true);
      return;
    }
    case TEK_Aggregate:
      llvm_unreachable("aggregate filtered out above");
    }
    llvm_unreachable("invalid TypeEvaluationKind");
  }

  // Catch record by value.
  assert(isa<RecordType>(CatchType) && "unexpected aggregate catch type");
  const CXXRecordDecl *CatchRD = CatchType->getAsCXXRecordDecl();
  CharUnits CaughtExnAlign = CGF.CGM.getClassPointerAlignment(CatchRD);

  const Expr *CopyExpr = CatchParam.getInit();
  if (!CopyExpr) {
    llvm::Value *RawAdjusted = callExcEnter(CGF, Exn, /*LeaveMightThrow=*/true);
    Address AdjustedExn(RawAdjusted, LLVMCatchTy, CaughtExnAlign);
    LValue Dest = CGF.MakeAddrLValue(ParamAddr, CatchType);
    LValue Src = CGF.MakeAddrLValue(AdjustedExn, CatchType);
    CGF.EmitAggregateCopy(Dest, Src, CatchType, AggValueSlot::DoesNotOverlap);
    return;
  }

  // Non-trivial copy construction: peek adjusted pointer via n_exc_enter(ex, 1)
  // before entering the catch handler.
  llvm::Value *PeekArgs[] = {Exn, llvm::ConstantInt::get(CGF.CGM.Int64Ty, 1)};
  llvm::CallInst *RawAdjusted =
      CGF.EmitNounwindRuntimeCall(getExcEnterFn(CGF.CGM), PeekArgs);
  Address AdjustedExn(RawAdjusted, LLVMCatchTy, CaughtExnAlign);

  CodeGenFunction::OpaqueValueMapping Opaque(
      CGF, OpaqueValueExpr::findInCopyConstruct(CopyExpr),
      CGF.MakeAddrLValue(AdjustedExn, CatchParam.getType()));

  // C++ [except.handle]: an exception thrown during copy-initialization of the
  // catch parameter calls std::terminate().
  CGF.EHStack.pushTerminate();
  CGF.EmitAggExpr(CopyExpr,
                  AggValueSlot::forAddr(ParamAddr, Qualifiers(),
                                        AggValueSlot::IsNotDestructed,
                                        AggValueSlot::DoesNotNeedGCBarriers,
                                        AggValueSlot::IsNotAliased,
                                        AggValueSlot::DoesNotOverlap));
  CGF.EHStack.popTerminate();
  Opaque.pop();

  callExcEnter(CGF, Exn, /*LeaveMightThrow=*/true);
}

class NocturneCXXABI final : public CGCXXABI {
  /// Cache of vtable globals keyed by class declaration.
  llvm::DenseMap<const CXXRecordDecl *, llvm::GlobalVariable *> VTables;

  /// List of thread_local wrapper functions to emit at the end of the TU.
  llvm::SmallVector<std::pair<const VarDecl *, llvm::Function *>, 8>
      ThreadWrappers;

  struct RTTINameInfo {
    llvm::GlobalVariable *GV;
    uint64_t NameBytes;
    uint64_t NameHash;
  };

  NocturneMangleContext &getNocturneMangleContext() {
    return cast<NocturneMangleContext>(CGCXXABI::getMangleContext());
  }

  llvm::StructType *getMemberFunctionPointerType() const {
    // struct n_cxx_member_fn_ptr {
    //   uint64_t target; int64_t this_adjust; uint64_t kind;
    // };
    return llvm::StructType::get(CGM.Int64Ty, CGM.Int64Ty, CGM.Int64Ty);
  }

  llvm::ConstantInt *getNullMemberDataPointer() const {
    return llvm::ConstantInt::get(CGM.getLLVMContext(),
                                  llvm::APInt::getSignedMinValue(64));
  }

  llvm::Constant *buildMemberFunctionPointer(const CXXMethodDecl *MD,
                                             CharUnits ThisAdjustment);

  QualType getSubVTablesParamType() const {
    // docs/nocturne-cxx-abi.md §1.2: const int64_t *sub_vtables
    return getContext().getPointerType(getContext().LongTy.withConst());
  }

  llvm::Value *getSubVTablesParameter(CodeGenFunction &CGF, GlobalDecl GD,
                                      bool ForVirtualBase, bool Delegating);

  llvm::Constant *getSingleArgCompleteDtor(llvm::FunctionCallee Dtor);

  RTTINameInfo emitRTTINameGlobal(QualType Ty, bool IsInternal);
  llvm::GlobalVariable *emitRTTIBaseArray(const CXXRecordDecl *RD,
                                          bool IsInternal);

  llvm::Function *getOrCreateThreadLocalWrapper(const VarDecl *VD);

public:
  explicit NocturneCXXABI(CodeGenModule &CGM) : CGCXXABI(CGM) {}

  bool isThisCompleteObject(GlobalDecl GD) const override {
    // Both Nocturne's single constructor and single unified destructor may be
    // called for base subobjects when the class has virtual bases; when a class
    // has no virtual bases or is final, CGCXXABI::buildThisParam already uses
    // complete alignment.
    return false;
  }

  bool classifyReturnType(CGFunctionInfo &FI) const override;

  RecordArgABI getRecordArgABI(const CXXRecordDecl *RD) const override {
    if (!RD->canPassInRegisters())
      return RAA_Indirect;
    return RAA_Default;
  }

  //===--------------------------------------------------------------------===//
  // Member pointers (docs/nocturne-cxx-abi.md §2)
  //===--------------------------------------------------------------------===//

  llvm::Type *ConvertMemberPointerType(const MemberPointerType *MPT) override;

  CGCallee EmitLoadOfMemberFunctionPointer(
      CodeGenFunction &CGF, const Expr *E, Address This,
      llvm::Value *&ThisPtrForCall, llvm::Value *MemPtr,
      const MemberPointerType *MPT) override;

  llvm::Value *EmitMemberDataPointerAddress(
      CodeGenFunction &CGF, const Expr *E, Address Base, llvm::Value *MemPtr,
      const MemberPointerType *MPT, bool IsInBounds) override;

  llvm::Value *EmitMemberPointerConversion(CodeGenFunction &CGF,
                                           const CastExpr *E,
                                           llvm::Value *Src) override;

  llvm::Constant *EmitMemberPointerConversion(const CastExpr *E,
                                              llvm::Constant *Src) override;

  bool isZeroInitializable(const MemberPointerType *MPT) override {
    // Data member pointer null is INT64_MIN (non-zero);
    // function member pointer null is {0, 0, 0}.
    return MPT->isMemberFunctionPointer();
  }

  llvm::Constant *EmitNullMemberPointer(const MemberPointerType *MPT) override;
  llvm::Constant *EmitMemberFunctionPointer(const CXXMethodDecl *MD) override;
  llvm::Constant *EmitMemberDataPointer(const MemberPointerType *MPT,
                                        CharUnits offset) override;
  llvm::Constant *EmitMemberPointer(const APValue &MP, QualType MPT) override;

  llvm::Value *EmitMemberPointerComparison(CodeGenFunction &CGF, llvm::Value *L,
                                           llvm::Value *R,
                                           const MemberPointerType *MPT,
                                           bool Inequality) override;

  llvm::Value *EmitMemberPointerIsNotNull(CodeGenFunction &CGF,
                                          llvm::Value *MemPtr,
                                          const MemberPointerType *MPT) override;

  //===--------------------------------------------------------------------===//
  // Exceptions (docs/nocturne-cxx-abi.md §7)
  //===--------------------------------------------------------------------===//

  void emitVirtualObjectDelete(CodeGenFunction &CGF, const CXXDeleteExpr *DE,
                               Address Ptr, QualType ElementType,
                               const CXXDestructorDecl *Dtor) override;
  void emitRethrow(CodeGenFunction &CGF, bool isNoReturn) override;
  void emitThrow(CodeGenFunction &CGF, const CXXThrowExpr *E) override;
  void emitBeginCatch(CodeGenFunction &CGF, const CXXCatchStmt *C) override;
  llvm::CallInst *emitTerminateForUnexpectedException(CodeGenFunction &CGF,
                                                      llvm::Value *Exn) override;

  //===--------------------------------------------------------------------===//
  // Flat 64-bit Self-Relative RTTI & dynamic_cast (docs/nocturne-cxx-abi.md §4)
  //===--------------------------------------------------------------------===//

  llvm::Constant *getAddrOfRTTIDescriptor(QualType Ty) override;
  CatchTypeInfo getAddrOfCXXCatchHandlerType(QualType Ty,
                                             QualType CatchHandlerType) override;

  bool shouldTypeidBeNullChecked(QualType SrcRecordTy) override { return true; }
  void EmitBadTypeidCall(CodeGenFunction &CGF) override;
  llvm::Value *EmitTypeid(CodeGenFunction &CGF, QualType SrcRecordTy,
                          Address ThisPtr,
                          llvm::Type *StdTypeInfoPtrTy) override;

  bool shouldDynamicCastCallBeNullChecked(bool SrcIsPtr,
                                          QualType SrcRecordTy) override {
    return SrcIsPtr;
  }
  bool shouldEmitExactDynamicCast(QualType DestRecordTy) override {
    // VTables are per-image CONSTANT tables (NOS_SYM_REPEATABLE), not globally
    // unique across .NOS images; n_cxx_cast compares via 64-bit FNV-1a hash
    // and length-bounded memcmp.
    return false;
  }
  llvm::Value *emitDynamicCastCall(CodeGenFunction &CGF, Address Value,
                                   QualType SrcRecordTy, QualType DestTy,
                                   QualType DestRecordTy,
                                   llvm::BasicBlock *CastEnd) override;
  llvm::Value *emitDynamicCastToVoid(CodeGenFunction &CGF, Address Value,
                                     QualType SrcRecordTy) override;
  std::optional<ExactDynamicCastInfo>
  getExactDynamicCastInfo(QualType SrcRecordTy, QualType DestTy,
                          QualType DestRecordTy) override {
    return std::nullopt;
  }
  llvm::Value *emitExactDynamicCast(CodeGenFunction &CGF, Address Value,
                                    QualType SrcRecordTy, QualType DestTy,
                                    QualType DestRecordTy,
                                    const ExactDynamicCastInfo &CastInfo,
                                    llvm::BasicBlock *CastSuccess,
                                    llvm::BasicBlock *CastFail) override {
    llvm_unreachable("exact dynamic_cast is disabled in Nocturne C++ ABI");
  }
  bool EmitBadCastCall(CodeGenFunction &CGF) override;

  //===--------------------------------------------------------------------===//
  // Constructors, Destructors, VTables & Thunks (docs/nocturne-cxx-abi.md §1,§3)
  //===--------------------------------------------------------------------===//

  bool canSpeculativelyEmitVTable(const CXXRecordDecl *RD) const override {
    return RD->hasDefinition();
  }

  llvm::Value *
  GetVirtualBaseClassOffset(CodeGenFunction &CGF, Address This,
                            const CXXRecordDecl *ClassDecl,
                            const CXXRecordDecl *BaseClassDecl) override;

  llvm::BasicBlock *
  EmitCtorCompleteObjectHandler(CodeGenFunction &CGF,
                                const CXXRecordDecl *RD) override;

  void EmitCXXConstructors(const CXXConstructorDecl *D) override;
  AddedStructorArgCounts
  buildStructorSignature(GlobalDecl GD,
                         SmallVectorImpl<CanQualType> &ArgTys) override;
  bool useThunkForDtorVariant(const CXXDestructorDecl *Dtor,
                              CXXDtorType DT) const override {
    return false;
  }
  void EmitCXXDestructors(const CXXDestructorDecl *D) override;
  void addImplicitStructorParams(CodeGenFunction &CGF, QualType &ResTy,
                                 FunctionArgList &Params) override;
  void EmitInstanceFunctionProlog(CodeGenFunction &CGF) override;
  AddedStructorArgs getImplicitConstructorArgs(CodeGenFunction &CGF,
                                               const CXXConstructorDecl *D,
                                               CXXCtorType Type,
                                               bool ForVirtualBase,
                                               bool Delegating) override;
  llvm::Value *getCXXDestructorImplicitParam(CodeGenFunction &CGF,
                                             const CXXDestructorDecl *DD,
                                             CXXDtorType Type,
                                             bool ForVirtualBase,
                                             bool Delegating) override;
  void EmitDestructorCall(CodeGenFunction &CGF, const CXXDestructorDecl *DD,
                          CXXDtorType Type, bool ForVirtualBase,
                          bool Delegating, Address This,
                          QualType ThisTy) override;
  void adjustCallArgsForDestructorThunk(CodeGenFunction &CGF, GlobalDecl GD,
                                        CallArgList &CallArgs) override;
  void emitCXXStructor(GlobalDecl GD) override;

  void emitVTableDefinitions(CodeGenVTables &CGVT,
                             const CXXRecordDecl *RD) override;
  bool isVirtualOffsetNeededForVTableField(CodeGenFunction &CGF,
                                           CodeGenFunction::VPtr Vptr) override;
  bool doStructorsInitializeVPtrs(const CXXRecordDecl *VTableClass) override {
    return true;
  }
  llvm::Constant *getVTableAddressPoint(BaseSubobject Base,
                                        const CXXRecordDecl *VTableClass) override;
  llvm::Value *getVTableAddressPointInStructor(
      CodeGenFunction &CGF, const CXXRecordDecl *VTableClass,
      BaseSubobject Base, const CXXRecordDecl *NearestVBase) override;
  llvm::GlobalVariable *getAddrOfVTable(const CXXRecordDecl *RD,
                                        CharUnits VPtrOffset) override;
  CGCallee getVirtualFunctionPointer(CodeGenFunction &CGF, GlobalDecl GD,
                                     Address This, llvm::Type *Ty,
                                     SourceLocation Loc) override;
  llvm::Value *EmitVirtualDestructorCall(
      CodeGenFunction &CGF, const CXXDestructorDecl *Dtor, CXXDtorType DtorType,
      Address This, DeleteOrMemberCallExpr E,
      llvm::CallBase **CallOrInvoke) override;
  void emitVirtualInheritanceTables(const CXXRecordDecl *RD) override;
  std::pair<llvm::Value *, const CXXRecordDecl *>
  LoadVTablePtr(CodeGenFunction &CGF, Address This,
                const CXXRecordDecl *RD) override;

  // サンクは vtable の項としてだけ使い、エクスポートしない（エクスポートする
  // のは vtable、型の記録、インラインでないメンバー：docs/nocturne-cxx-abi.md の
  // 4.1）。
  bool exportThunk() override { return false; }
  void setThunkLinkage(llvm::Function *Thunk, bool ForVTable, GlobalDecl GD,
                       bool ReturnAdjustment) override;
  llvm::Value *performThisAdjustment(CodeGenFunction &CGF, Address This,
                                     const CXXRecordDecl *UnadjustedClass,
                                     const ThunkInfo &TI) override;
  llvm::Value *performReturnAdjustment(CodeGenFunction &CGF, Address Ret,
                                       const CXXRecordDecl *UnadjustedClass,
                                       const ReturnAdjustment &RA) override;

  size_t getSrcArgforCopyCtor(const CXXConstructorDecl *CD,
                              FunctionArgList &Args) const override {
    // Args is [this, src, ...] or [this, sub_vtables, src, ...].
    if (Args.size() > 1 && isa<ImplicitParamDecl>(Args[1]))
      return 2;
    return 1;
  }

  StringRef GetPureVirtualCallName() override {
    return "n_cxx_panic_pure_virtual";
  }
  StringRef GetDeletedVirtualCallName() override {
    return "n_cxx_panic_deleted_virtual";
  }

  bool NeedsVTTParameter(GlobalDecl GD) override;

  //===--------------------------------------------------------------------===//
  // 16-Byte Self-Describing Array Header (docs/nocturne-cxx-abi.md §6.2)
  //===--------------------------------------------------------------------===//

  CharUnits getArrayCookieSizeImpl(QualType elementType) override;
  Address InitializeArrayCookie(CodeGenFunction &CGF, Address NewPtr,
                                llvm::Value *NumElements,
                                const CXXNewExpr *expr,
                                QualType ElementType) override;
  void ReadArrayCookie(CodeGenFunction &CGF, Address Ptr,
                       const CXXDeleteExpr *expr, QualType ElementType,
                       llvm::Value *&NumElements, llvm::Value *&AllocPtr,
                       CharUnits &CookieSize) override;
  llvm::Value *readArrayCookieImpl(CodeGenFunction &CGF, Address ptr,
                                   CharUnits cookieSize) override;

  //===--------------------------------------------------------------------===//
  // 64-bit Atomic Static Gates, Finalizers & TLS (docs/nocturne-cxx-abi.md §6-7)
  //===--------------------------------------------------------------------===//

  void EmitGuardedInit(CodeGenFunction &CGF, const VarDecl &D,
                       llvm::GlobalVariable *DeclPtr,
                       bool PerformInit) override;
  void registerGlobalDtor(CodeGenFunction &CGF, const VarDecl &D,
                          llvm::FunctionCallee Dtor,
                          llvm::Constant *Addr) override;
  void EmitThreadLocalInitFuncs(
      CodeGenModule &CGM, ArrayRef<const VarDecl *> CXXThreadLocals,
      ArrayRef<llvm::Function *> CXXThreadLocalInits,
      ArrayRef<const VarDecl *> CXXThreadLocalInitVars) override;
  bool usesThreadWrapperFunction(const VarDecl *VD) const override {
    return !isEmittedWithConstantInitializer(VD) || mayNeedDestruction(VD);
  }
  LValue EmitThreadLocalVarDeclLValue(CodeGenFunction &CGF, const VarDecl *VD,
                                      QualType LValType) override;
};

} // end anonymous namespace

//===----------------------------------------------------------------------===//
// Return / Record ABI Classification
//===----------------------------------------------------------------------===//

bool NocturneCXXABI::classifyReturnType(CGFunctionInfo &FI) const {
  const CXXRecordDecl *RD = FI.getReturnType()->getAsCXXRecordDecl();
  if (!RD || RD->canPassInRegisters())
    return false;

  CharUnits Align = CGM.getContext().getTypeAlignInChars(FI.getReturnType());
  LangAS SRetAS = CGM.getTargetCodeGenInfo().getSRetAddrSpace(RD);
  unsigned AS = CGM.getContext().getTargetAddressSpace(SRetAS);
  FI.getReturnInfo() =
      ABIArgInfo::getIndirect(Align, /*AddrSpace=*/AS, /*ByVal=*/false);
  return true;
}

//===----------------------------------------------------------------------===//
// Member Pointers (docs/nocturne-cxx-abi.md §2)
//===----------------------------------------------------------------------===//

llvm::Type *
NocturneCXXABI::ConvertMemberPointerType(const MemberPointerType *MPT) {
  if (MPT->isMemberFunctionPointer())
    return getMemberFunctionPointerType();
  return CGM.Int64Ty;
}

llvm::Constant *
NocturneCXXABI::EmitNullMemberPointer(const MemberPointerType *MPT) {
  if (MPT->isMemberFunctionPointer())
    return llvm::ConstantAggregateZero::get(getMemberFunctionPointerType());
  return getNullMemberDataPointer();
}

llvm::Constant *
NocturneCXXABI::buildMemberFunctionPointer(const CXXMethodDecl *MD,
                                           CharUnits ThisAdjustment) {
  MD = MD->getCanonicalDecl();
  llvm::Constant *Target;
  llvm::Constant *Kind;

  if (MD->isVirtual()) {
    // docs/nocturne-cxx-abi.md §2.2:
    //   kind == 1: target is the 0-based slot index into vptr[slot].
    uint64_t Slot;
    if (const auto *DD = dyn_cast<CXXDestructorDecl>(MD))
      Slot = CGM.getNocturneVTableContext().getMethodVTableSlot(
          GlobalDecl(DD, Dtor_Unified));
    else
      Slot = CGM.getNocturneVTableContext().getMethodVTableSlot(MD);

    Target = llvm::ConstantInt::get(CGM.Int64Ty, Slot);
    Kind = llvm::ConstantInt::get(CGM.Int64Ty, 1);
  } else {
    llvm::Constant *FnPtr = CGM.GetAddrOfFunction(MD);
    Target = llvm::ConstantExpr::getPtrToInt(FnPtr, CGM.Int64Ty);
    Kind = llvm::ConstantInt::get(CGM.Int64Ty, 0);
  }

  llvm::Constant *Adj =
      llvm::ConstantInt::getSigned(CGM.Int64Ty, ThisAdjustment.getQuantity());
  return llvm::ConstantStruct::get(getMemberFunctionPointerType(),
                                   {Target, Adj, Kind});
}

llvm::Constant *
NocturneCXXABI::EmitMemberFunctionPointer(const CXXMethodDecl *MD) {
  return buildMemberFunctionPointer(MD, CharUnits::Zero());
}

llvm::Constant *
NocturneCXXABI::EmitMemberDataPointer(const MemberPointerType *MPT,
                                      CharUnits Offset) {
  return llvm::ConstantInt::getSigned(CGM.Int64Ty, Offset.getQuantity());
}

llvm::Constant *NocturneCXXABI::EmitMemberPointer(const APValue &MP,
                                                  QualType MPType) {
  const MemberPointerType *MPT = MPType->castAs<MemberPointerType>();
  const ValueDecl *MPD = MP.getMemberPointerDecl();
  if (!MPD)
    return EmitNullMemberPointer(MPT);

  CharUnits ThisAdjustment = getContext().getMemberPointerPathAdjustment(MP);

  if (const auto *MD = dyn_cast<CXXMethodDecl>(MPD))
    return buildMemberFunctionPointer(MD, ThisAdjustment);

  getContext().recordMemberDataPointerEvaluation(MPD);
  CharUnits FieldOffset =
      getContext().toCharUnitsFromBits(getContext().getFieldOffset(MPD));
  return EmitMemberDataPointer(MPT, ThisAdjustment + FieldOffset);
}

CGCallee NocturneCXXABI::EmitLoadOfMemberFunctionPointer(
    CodeGenFunction &CGF, const Expr *E, Address This,
    llvm::Value *&ThisPtrForCall, llvm::Value *MemPtr,
    const MemberPointerType *MPT) {
  CGBuilderTy &Builder = CGF.Builder;

  llvm::Value *Target = Builder.CreateExtractValue(MemPtr, 0, "memptr.target");
  llvm::Value *ThisAdj = Builder.CreateExtractValue(MemPtr, 1, "memptr.adj");
  llvm::Value *Kind = Builder.CreateExtractValue(MemPtr, 2, "memptr.kind");

  // Adjust 'this' by this_adjust bytes.
  llvm::Value *ThisBytePtr = This.emitRawPointer(CGF);
  llvm::Value *AdjThis =
      Builder.CreateInBoundsGEP(CGF.Int8Ty, ThisBytePtr, ThisAdj, "this.adj");
  ThisPtrForCall = AdjThis;

  llvm::Value *IsVirtual = Builder.CreateICmpNE(
      Kind, llvm::ConstantInt::get(CGM.Int64Ty, 0), "memptr.isvirtual");

  llvm::BasicBlock *VirtualBB = CGF.createBasicBlock("memptr.virtual");
  llvm::BasicBlock *NonVirtualBB = CGF.createBasicBlock("memptr.nonvirtual");
  llvm::BasicBlock *EndBB = CGF.createBasicBlock("memptr.end");

  Builder.CreateCondBr(IsVirtual, VirtualBB, NonVirtualBB);

  // Virtual dispatch (docs/nocturne-cxx-abi.md §2.2, §3.1-§3.2):
  //   vptr = *(const int64_t *const *)adj_this  // points to methods[0]
  //   fn   = (const uint8_t *)vptr + vptr[target]
  CGF.EmitBlock(VirtualBB);
  llvm::LoadInst *VPtr = Builder.CreateAlignedLoad(
      CGM.GlobalsInt8PtrTy, AdjThis, CGF.getPointerAlign(), "vptr");
  CGM.DecorateInstructionWithTBAA(
      VPtr, CGM.getTBAAVTablePtrAccessInfo(CGM.GlobalsInt8PtrTy));
  llvm::Value *SlotPtr =
      Builder.CreateGEP(CGM.Int64Ty, VPtr, Target, "memptr.vslot");
  llvm::Value *Rel = Builder.CreateAlignedLoad(CGM.Int64Ty, SlotPtr,
                                               llvm::Align(8), "memptr.vrel");
  llvm::Value *VFn = Builder.CreateGEP(CGF.Int8Ty, VPtr, Rel, "memptr.vfn");
  CGF.EmitBranch(EndBB);

  // Non-virtual dispatch: fn = (void *)target.
  CGF.EmitBlock(NonVirtualBB);
  llvm::Value *NVFn =
      Builder.CreateIntToPtr(Target, CGF.Int8PtrTy, "memptr.nvfn");
  CGF.EmitBranch(EndBB);

  CGF.EmitBlock(EndBB);
  llvm::PHINode *FnPtr = Builder.CreatePHI(CGF.Int8PtrTy, 2, "memptr.fn");
  FnPtr->addIncoming(VFn, VirtualBB);
  FnPtr->addIncoming(NVFn, NonVirtualBB);

  const auto *FPT = MPT->getPointeeType()->castAs<FunctionProtoType>();
  return CGCallee(CGCalleeInfo(FPT, MPT->getMostRecentCXXRecordDecl()), FnPtr);
}

llvm::Value *NocturneCXXABI::EmitMemberDataPointerAddress(
    CodeGenFunction &CGF, const Expr *E, Address Base, llvm::Value *MemPtr,
    const MemberPointerType *MPT, bool IsInBounds) {
  llvm::Value *BasePtr = Base.emitRawPointer(CGF);
  if (IsInBounds)
    return CGF.Builder.CreateInBoundsGEP(CGF.Int8Ty, BasePtr, MemPtr,
                                         "memptr.offset");
  return CGF.Builder.CreateGEP(CGF.Int8Ty, BasePtr, MemPtr, "memptr.offset");
}

llvm::Value *NocturneCXXABI::EmitMemberPointerConversion(CodeGenFunction &CGF,
                                                         const CastExpr *E,
                                                         llvm::Value *Src) {
  assert(E->getCastKind() == CK_DerivedToBaseMemberPointer ||
         E->getCastKind() == CK_BaseToDerivedMemberPointer ||
         E->getCastKind() == CK_ReinterpretMemberPointer);

  if (E->getCastKind() == CK_ReinterpretMemberPointer)
    return Src;

  llvm::Constant *Adj = getMemberPointerAdjustment(E);
  if (!Adj)
    return Src;

  bool DerivedToBase = (E->getCastKind() == CK_DerivedToBaseMemberPointer);
  const auto *MPT = E->getType()->castAs<MemberPointerType>();
  CGBuilderTy &Builder = CGF.Builder;

  if (!MPT->isMemberFunctionPointer()) {
    llvm::ConstantInt *NullVal = getNullMemberDataPointer();
    llvm::Value *IsNull = Builder.CreateICmpEQ(Src, NullVal, "memptr.isnull");
    llvm::Value *Adjusted = DerivedToBase ? Builder.CreateSub(Src, Adj)
                                          : Builder.CreateAdd(Src, Adj);
    return Builder.CreateSelect(IsNull, Src, Adjusted, "memptr.converted");
  }

  llvm::Value *OldAdj = Builder.CreateExtractValue(Src, 1, "memptr.adj");
  llvm::Value *NewAdj = DerivedToBase ? Builder.CreateSub(OldAdj, Adj)
                                      : Builder.CreateAdd(OldAdj, Adj);
  return Builder.CreateInsertValue(Src, NewAdj, 1, "memptr.converted");
}

llvm::Constant *NocturneCXXABI::EmitMemberPointerConversion(
    const CastExpr *E, llvm::Constant *Src) {
  assert(E->getCastKind() == CK_DerivedToBaseMemberPointer ||
         E->getCastKind() == CK_BaseToDerivedMemberPointer ||
         E->getCastKind() == CK_ReinterpretMemberPointer);

  if (E->getCastKind() == CK_ReinterpretMemberPointer)
    return Src;

  llvm::Constant *Adj = getMemberPointerAdjustment(E);
  if (!Adj)
    return Src;

  bool DerivedToBase = (E->getCastKind() == CK_DerivedToBaseMemberPointer);
  const auto *MPT = E->getType()->castAs<MemberPointerType>();

  if (!MPT->isMemberFunctionPointer()) {
    if (auto *CI = dyn_cast<llvm::ConstantInt>(Src)) {
      if (CI->getValue() == llvm::APInt::getSignedMinValue(64))
        return Src;
    }
    return DerivedToBase ? llvm::ConstantExpr::getSub(Src, Adj)
                         : llvm::ConstantExpr::getAdd(Src, Adj);
  }

  // Keep null member function pointer {0, 0, 0} canonical.
  if (Src->isNullValue())
    return Src;

  llvm::Constant *Target = Src->getAggregateElement(0u);
  llvm::Constant *OldAdj = Src->getAggregateElement(1u);
  llvm::Constant *Kind = Src->getAggregateElement(2u);
  if (Target->isNullValue() && Kind->isNullValue())
    return EmitNullMemberPointer(MPT);

  llvm::Constant *NewAdj = DerivedToBase
                               ? llvm::ConstantExpr::getSub(OldAdj, Adj)
                               : llvm::ConstantExpr::getAdd(OldAdj, Adj);
  return llvm::ConstantStruct::get(getMemberFunctionPointerType(),
                                   {Target, NewAdj, Kind});
}

llvm::Value *NocturneCXXABI::EmitMemberPointerComparison(
    CodeGenFunction &CGF, llvm::Value *L, llvm::Value *R,
    const MemberPointerType *MPT, bool Inequality) {
  CGBuilderTy &Builder = CGF.Builder;

  if (!MPT->isMemberFunctionPointer()) {
    return Inequality ? Builder.CreateICmpNE(L, R, "memptr.ne")
                      : Builder.CreateICmpEQ(L, R, "memptr.eq");
  }

  // docs/nocturne-cxx-abi.md §2.2:
  // Equal iff both are null (kind == 0 && target == 0), OR all three words
  // (target, this_adjust, kind) match.
  llvm::Value *LTarget = Builder.CreateExtractValue(L, 0);
  llvm::Value *LAdj = Builder.CreateExtractValue(L, 1);
  llvm::Value *LKind = Builder.CreateExtractValue(L, 2);

  llvm::Value *RTarget = Builder.CreateExtractValue(R, 0);
  llvm::Value *RAdj = Builder.CreateExtractValue(R, 1);
  llvm::Value *RKind = Builder.CreateExtractValue(R, 2);

  llvm::Value *EqTarget = Builder.CreateICmpEQ(LTarget, RTarget);
  llvm::Value *EqKind = Builder.CreateICmpEQ(LKind, RKind);
  llvm::Value *EqAdj = Builder.CreateICmpEQ(LAdj, RAdj);
  llvm::Value *LIsNull = Builder.CreateICmpEQ(
      Builder.CreateOr(LTarget, LKind),
      llvm::ConstantInt::get(CGM.Int64Ty, 0));

  llvm::Value *Eq = Builder.CreateAnd(Builder.CreateAnd(EqTarget, EqKind),
                                      Builder.CreateOr(EqAdj, LIsNull),
                                      "memptr.eq");
  return Inequality ? Builder.CreateNot(Eq, "memptr.ne") : Eq;
}

llvm::Value *NocturneCXXABI::EmitMemberPointerIsNotNull(
    CodeGenFunction &CGF, llvm::Value *MemPtr, const MemberPointerType *MPT) {
  CGBuilderTy &Builder = CGF.Builder;
  if (!MPT->isMemberFunctionPointer()) {
    return Builder.CreateICmpNE(MemPtr, getNullMemberDataPointer(),
                                "memptr.tobool");
  }
  // Non-null iff !(kind == 0 && target == 0), i.e. (target | kind) != 0.
  llvm::Value *Target = Builder.CreateExtractValue(MemPtr, 0);
  llvm::Value *Kind = Builder.CreateExtractValue(MemPtr, 2);
  llvm::Value *Or = Builder.CreateOr(Target, Kind);
  return Builder.CreateICmpNE(Or, llvm::ConstantInt::get(CGM.Int64Ty, 0),
                              "memptr.tobool");
}

//===----------------------------------------------------------------------===//
// Single-Arg Complete Destructor Trampoline for Runtime Callbacks
//===----------------------------------------------------------------------===//

llvm::Constant *
NocturneCXXABI::getSingleArgCompleteDtor(llvm::FunctionCallee Dtor) {
  // ランタイムは void (*)(void *) として呼ぶので、その型の前向きの CFI の
  // 識別子を持つ包みを通す。解体子は this の型と mode の引数を持ち、識別子が
  // 違う。包みは dtor(obj[, COMPLETE]) を末尾で呼ぶ。
  llvm::FunctionType *FTy = Dtor.getFunctionType();
  SmallString<256> WrapperName;
  WrapperName.append("__nocturne_dtor1$");
  WrapperName.append(Dtor.getCallee()->getName());
  if (llvm::Function *Existing = CGM.getModule().getFunction(WrapperName))
    return Existing;

  llvm::FunctionType *WrapTy =
      llvm::FunctionType::get(CGM.VoidTy, CGM.Int8PtrTy, /*isVarArg=*/false);
  llvm::Function *WrapFn = llvm::Function::Create(
      WrapTy, llvm::GlobalValue::InternalLinkage, WrapperName.str(),
      &CGM.getModule());
  WrapFn->setDSOLocal(true);
  WrapFn->setUnnamedAddr(llvm::GlobalValue::UnnamedAddr::Global);
  CGM.SetLLVMFunctionAttributesForDefinition(nullptr, WrapFn);
  CGM.setKCFIType(WrapFn,
                  llvm::ConstantInt::get(CGM.Int64Ty,
                                         llvm::getKCFITypeID(
                                             llvm::KCFIPointerFunctionType)));

  llvm::BasicBlock *BB =
      llvm::BasicBlock::Create(CGM.getLLVMContext(), "entry", WrapFn);
  CGBuilderTy Builder(CGM, BB);
  SmallVector<llvm::Value *, 2> Args = {WrapFn->getArg(0)};
  if (FTy->getNumParams() > 1)
    Args.push_back(llvm::ConstantInt::get(CGM.Int64Ty, N_CXX_DTOR_COMPLETE));
  llvm::CallInst *CI = Builder.CreateCall(Dtor, Args);
  if (auto *TargetFn = dyn_cast<llvm::Function>(Dtor.getCallee()))
    CI->setCallingConv(TargetFn->getCallingConv());
  CI->setTailCallKind(llvm::CallInst::TCK_Tail);
  Builder.CreateRetVoid();
  return WrapFn;
}

//===----------------------------------------------------------------------===//
// Exceptions (docs/nocturne-cxx-abi.md §7)
//===----------------------------------------------------------------------===//

void NocturneCXXABI::emitVirtualObjectDelete(CodeGenFunction &CGF,
                                             const CXXDeleteExpr *DE,
                                             Address Ptr, QualType ElementType,
                                             const CXXDestructorDecl *Dtor) {
  bool UseGlobalDelete = DE->isGlobalDelete();
  if (UseGlobalDelete) {
    llvm::Value *CompletePtr = emitDynamicCastToVoid(CGF, Ptr, ElementType);
    CGF.pushCallObjectDeleteCleanup(DE->getOperatorDelete(), CompletePtr,
                                    ElementType);
  }

  CXXDtorType DtorType = UseGlobalDelete ? Dtor_Complete : Dtor_Deleting;
  EmitVirtualDestructorCall(CGF, Dtor, DtorType, Ptr, DE,
                            /*CallOrInvoke=*/nullptr);

  if (UseGlobalDelete)
    CGF.PopCleanupBlock();
}

void NocturneCXXABI::emitRethrow(CodeGenFunction &CGF, bool isNoReturn) {
  // docs/nocturne-cxx-abi.md §7: n_exc_raise(NULL) rethrows active exception.
  llvm::CallBase *Call = CGF.EmitRuntimeCallOrInvoke(
      getExcRaiseFn(CGM), llvm::ConstantPointerNull::get(CGM.Int8PtrTy));
  if (isNoReturn) {
    Call->setDoesNotReturn();
    CGF.Builder.CreateUnreachable();
  }
}

void NocturneCXXABI::emitThrow(CodeGenFunction &CGF, const CXXThrowExpr *E) {
  QualType ThrowType = E->getSubExpr()->getType();
  uint64_t TypeSize = getContext().getTypeSizeInChars(ThrowType).getQuantity();

  llvm::Constant *TypeInfo =
      CGM.GetAddrOfRTTIDescriptor(ThrowType, /*ForEH=*/true);

  llvm::Constant *DtorPtr = llvm::ConstantPointerNull::get(CGM.Int8PtrTy);
  if (const auto *RT = ThrowType->getAs<RecordType>()) {
    const auto *RD = cast<CXXRecordDecl>(RT->getDecl());
    if (!RD->hasTrivialDestructor()) {
      const CXXDestructorDecl *Dtor = RD->getDestructor();
      llvm::FunctionCallee DtorCallee =
          CGM.getAddrAndTypeOfCXXStructor(GlobalDecl(Dtor, Dtor_Unified));
      DtorPtr = getSingleArgCompleteDtor(DtorCallee);
    }
  }

  // Allocate and initialize exception header in a single call.
  llvm::Value *PrepareArgs[] = {
      llvm::ConstantInt::get(CGM.Int64Ty, TypeSize), TypeInfo, DtorPtr};
  llvm::Value *ExnPtr = CGF.EmitNounwindRuntimeCall(
      getExcPrepareFn(CGM), PrepareArgs, "exception");

  // Initialize exception object (pushes n_exc_discard EH cleanup and
  // deactivates it upon successful construction).
  CharUnits ExnAlign = getContext().getTypeAlignInChars(ThrowType);
  CGF.EmitAnyExprToExn(E->getSubExpr(), Address(ExnPtr, CGF.Int8Ty, ExnAlign));

  CGF.EmitRuntimeCallOrInvoke(getExcRaiseFn(CGM), ExnPtr)->setDoesNotReturn();
  CGF.Builder.CreateUnreachable();
}

void NocturneCXXABI::emitBeginCatch(CodeGenFunction &CGF,
                                    const CXXCatchStmt *C) {
  VarDecl *CatchParam = C->getExceptionDecl();
  if (!CatchParam) {
    llvm::Value *Exn = CGF.getExceptionFromSlot();
    callExcEnter(CGF, Exn, /*LeaveMightThrow=*/true);
    return;
  }

  CodeGenFunction::AutoVarEmission Var = CGF.EmitAutoVarAlloca(*CatchParam);
  {
    ApplyAtomGroup Grp(CGF.getDebugInfo());
    initCatchParam(CGF, *CatchParam, Var.getObjectAddress(CGF),
                   C->getBeginLoc());
  }
  CGF.EmitAutoVarCleanups(Var);
}

llvm::CallInst *
NocturneCXXABI::emitTerminateForUnexpectedException(CodeGenFunction &CGF,
                                                    llvm::Value *Exn) {
  return CGF.EmitNounwindRuntimeCall(
      getPanicFn(CGM),
      llvm::ConstantInt::get(CGM.Int64Ty, N_CXX_PANIC_TERMINATE));
}

//===----------------------------------------------------------------------===//
// Flat 64-bit Self-Relative RTTI (docs/nocturne-cxx-abi.md §4)
//===----------------------------------------------------------------------===//

NocturneCXXABI::RTTINameInfo
NocturneCXXABI::emitRTTINameGlobal(QualType Ty, bool IsInternal) {
  SmallString<256> SymName;
  {
    llvm::raw_svector_ostream Out(SymName);
    getMangleContext().mangleCXXRTTIName(Ty, Out);
  }

  // N!ts:<type> -> canonical type name string is <type> (strip 5-byte prefix).
  StringRef SymRef = SymName.str();
  StringRef RawName = SymRef.starts_with("N!ts:") ? SymRef.substr(5) : SymRef;
  uint64_t NameBytes = RawName.size();
  uint64_t NameHash = fnv1a64(RawName);

  if (llvm::GlobalVariable *Existing = CGM.getModule().getNamedGlobal(SymRef))
    return {Existing, NameBytes, NameHash};

  // Trailing NUL is emitted for std::type_info::name() C-string API; runtime
  // equality/ordering always uses name_bytes + memcmp.
  llvm::Constant *Init =
      llvm::ConstantDataArray::getString(CGM.getLLVMContext(), RawName);
  auto Linkage = IsInternal ? llvm::GlobalValue::InternalLinkage
                            : llvm::GlobalValue::LinkOnceODRLinkage;

  llvm::GlobalVariable *GV = new llvm::GlobalVariable(
      CGM.getModule(), Init->getType(), /*isConstant=*/true, Linkage, Init,
      SymRef);
  GV->setAlignment(llvm::Align(1));
  GV->setUnnamedAddr(llvm::GlobalValue::UnnamedAddr::Global);
  GV->setDSOLocal(true);
  if (CGM.supportsCOMDAT() && GV->isWeakForLinker())
    GV->setComdat(CGM.getModule().getOrInsertComdat(GV->getName()));

  return {GV, NameBytes, NameHash};
}

llvm::GlobalVariable *
NocturneCXXABI::emitRTTIBaseArray(const CXXRecordDecl *RD, bool IsInternal) {
  SmallString<256> BaseArrName;
  {
    llvm::raw_svector_ostream Out(BaseArrName);
    getNocturneMangleContext().mangleCXXRTTIBaseArray(RD, Out);
  }

  if (llvm::GlobalVariable *Existing =
          CGM.getModule().getNamedGlobal(BaseArrName))
    return Existing;

  const ASTRecordLayout &Layout = getContext().getASTRecordLayout(RD);

  // Pre-emit base RTTI descriptors so all target globals exist before building
  // the self-relative constant array.
  SmallVector<llvm::Constant *, 4> BaseTIs;
  BaseTIs.reserve(RD->getNumBases());
  for (const CXXBaseSpecifier &Base : RD->bases())
    BaseTIs.push_back(getAddrOfRTTIDescriptor(Base.getType()));

  ConstantInitBuilder Builder(CGM);
  auto Arr = Builder.beginArray();

  unsigned Idx = 0;
  for (const CXXBaseSpecifier &Base : RD->bases()) {
    const CXXRecordDecl *BaseRD = Base.getType()->getAsCXXRecordDecl();
    // docs/nocturne-cxx-abi.md §4:
    //   non-virtual: byte offset from derived start.
    //   virtual: signed negative byte offset from vptr to inline vbase slot.
    int64_t Location =
        Base.isVirtual()
            ? CGM.getNocturneVTableContext()
                  .getVirtualBaseOffsetOffset(RD, BaseRD)
                  .getQuantity()
            : Layout.getBaseClassOffset(BaseRD).getQuantity();
    uint64_t BFlags = 0;
    if (Base.isVirtual())
      BFlags |= N_CXX_BASE_VIRTUAL;
    if (Base.getAccessSpecifier() == AS_public)
      BFlags |= N_CXX_BASE_PUBLIC;

    // struct n_cxx_base_entry (24 bytes):
    //   { int64_t type_rel; int64_t location; uint64_t flags; }
    auto Entry = Arr.beginStruct();
    Entry.addRelativeOffsetToPosition(CGM.Int64Ty, BaseTIs[Idx++],
                                      /*position=*/0);
    Entry.addInt(CGM.Int64Ty, static_cast<uint64_t>(Location),
                 /*isSigned=*/true);
    Entry.addInt(CGM.Int64Ty, BFlags);
    Entry.finishAndAddTo(Arr);
  }

  auto Linkage = IsInternal ? llvm::GlobalValue::InternalLinkage
                            : llvm::GlobalValue::LinkOnceODRLinkage;
  llvm::GlobalVariable *GV = Arr.finishAndCreateGlobal(
      BaseArrName, CharUnits::fromQuantity(8), /*constant=*/true, Linkage);
  GV->setUnnamedAddr(llvm::GlobalValue::UnnamedAddr::Global);
  GV->setDSOLocal(true);
  if (CGM.supportsCOMDAT() && GV->isWeakForLinker())
    GV->setComdat(CGM.getModule().getOrInsertComdat(GV->getName()));
  return GV;
}

llvm::Constant *NocturneCXXABI::getAddrOfRTTIDescriptor(QualType Ty) {
  Ty = getContext().getCanonicalType(Ty).getUnqualifiedType();

  const auto *RT = dyn_cast<RecordType>(Ty);
  const CXXRecordDecl *RD =
      RT ? dyn_cast<CXXRecordDecl>(RT->getDecl()) : nullptr;
  bool IsIncompleteClass = RD && !RD->hasDefinition();

  SmallString<256> SymName;
  {
    llvm::raw_svector_ostream Out(SymName);
    getMangleContext().mangleCXXRTTI(Ty, Out);
  }

  // 不完全なクラスの型の記録は作らず、名前で引く（同じイメージの完全な定義か、
  // インポート：docs/nocturne-cxx-abi.md の 4.1）。この翻訳単位で後から完全に
  // なれば、同じ名前の定義が宣言に代わる。インポートの印を持つクラスの型の
  // 記録は、それをエクスポートするライブラリーにある（4 章）。
  bool IsElsewhere =
      RD && (IsIncompleteClass || RD->hasAttr<NocturneImportAttr>());
  llvm::GlobalVariable *Declared = CGM.getModule().getNamedGlobal(SymName);
  if (Declared && (!Declared->isDeclaration() || IsElsewhere))
    return Declared;
  if (IsElsewhere) {
    auto *Decl = new llvm::GlobalVariable(
        CGM.getModule(), CGM.Int64Ty, /*isConstant=*/true,
        llvm::GlobalValue::ExternalLinkage, /*Initializer=*/nullptr, SymName);
    Decl->setDSOLocal(true);
    CGM.setNocturneMarks(Decl, RD);
    return Decl;
  }

  bool IsInternal = !isExternallyVisible(Ty->getLinkage());
  uint64_t Flags = IsInternal ? N_CXX_TYPE_INTERNAL : 0;

  RTTINameInfo NameInfo = emitRTTINameGlobal(Ty, IsInternal);

  // Determine kind, flags, and referenced descriptors BEFORE creating this
  // descriptor's ConstantInitBuilder.
  uint64_t Kind = N_CXX_TYPE_SCALAR;
  uint64_t BaseCount = 0;
  llvm::GlobalVariable *BasesGV = nullptr;
  llvm::Constant *PointeeTI = nullptr;
  llvm::Constant *RecordTI = nullptr;

  switch (Ty->getTypeClass()) {
  case Type::Record: {
    Kind = N_CXX_TYPE_RECORD;
    if (RD) {
      if (hasVirtualOrRepeatedBases(RD))
        Flags |= N_CXX_TYPE_DIAMOND;
      BaseCount = RD->getNumBases();
      if (BaseCount > 0)
        BasesGV = emitRTTIBaseArray(RD, IsInternal);
    }
    break;
  }

  case Type::Pointer:
  case Type::BlockPointer:
  case Type::ObjCObjectPointer: {
    Kind = N_CXX_TYPE_POINTER;
    QualType PointeeTy = Ty->getPointeeType();
    Qualifiers Quals;
    QualType UnqualPointee =
        getContext().getUnqualifiedArrayType(PointeeTy, Quals);
    if (Quals.hasConst())
      Flags |= N_CXX_TYPE_CONST;
    if (Quals.hasVolatile())
      Flags |= N_CXX_TYPE_VOLATILE;
    if (Quals.hasRestrict())
      Flags |= N_CXX_TYPE_RESTRICT;
    if (const auto *FPT = UnqualPointee->getAs<FunctionProtoType>()) {
      if (FPT->isNothrow()) {
        Flags |= N_CXX_TYPE_NOEXCEPT;
        UnqualPointee = getContext().getFunctionTypeWithExceptionSpec(
            UnqualPointee, FunctionProtoType::ExceptionSpecInfo(EST_None));
      }
    }
    PointeeTI = getAddrOfRTTIDescriptor(UnqualPointee);
    break;
  }

  case Type::MemberPointer: {
    Kind = N_CXX_TYPE_MEMBER_PTR;
    const auto *MPT = cast<MemberPointerType>(Ty);
    QualType PointeeTy = MPT->getPointeeType();
    Qualifiers Quals;
    QualType UnqualPointee =
        getContext().getUnqualifiedArrayType(PointeeTy, Quals);
    if (Quals.hasConst())
      Flags |= N_CXX_TYPE_CONST;
    if (Quals.hasVolatile())
      Flags |= N_CXX_TYPE_VOLATILE;
    if (Quals.hasRestrict())
      Flags |= N_CXX_TYPE_RESTRICT;
    if (const auto *FPT = UnqualPointee->getAs<FunctionProtoType>()) {
      if (FPT->isNothrow()) {
        Flags |= N_CXX_TYPE_NOEXCEPT;
        UnqualPointee = getContext().getFunctionTypeWithExceptionSpec(
            UnqualPointee, FunctionProtoType::ExceptionSpecInfo(EST_None));
      }
    }
    QualType RecordTy =
        getContext().getCanonicalTagType(MPT->getMostRecentCXXRecordDecl());
    PointeeTI = getAddrOfRTTIDescriptor(UnqualPointee);
    RecordTI = getAddrOfRTTIDescriptor(RecordTy);
    break;
  }

  case Type::ConstantArray:
  case Type::IncompleteArray:
  case Type::VariableArray:
    Kind = N_CXX_TYPE_ARRAY;
    break;

  case Type::FunctionProto:
    Kind = N_CXX_TYPE_FUNCTION;
    if (cast<FunctionProtoType>(Ty)->isNothrow())
      Flags |= N_CXX_TYPE_NOEXCEPT;
    break;

  case Type::FunctionNoProto:
    Kind = N_CXX_TYPE_FUNCTION;
    break;

  case Type::Enum:
    Kind = N_CXX_TYPE_ENUM;
    break;

  default:
    Kind = N_CXX_TYPE_SCALAR;
    break;
  }

  // Emit descriptor struct with all self-relative offsets relative to &self
  // (field 0).
  ConstantInitBuilder Builder(CGM);
  auto S = Builder.beginStruct();
  // struct n_cxx_type head (40 bytes):
  //   { uint64_t kind; uint64_t flags; int64_t name_rel;
  //     uint64_t name_bytes; uint64_t name_hash; }
  S.addInt(CGM.Int64Ty, Kind);
  S.addInt(CGM.Int64Ty, Flags);
  S.addRelativeOffsetToPosition(CGM.Int64Ty, NameInfo.GV, /*position=*/0);
  S.addInt(CGM.Int64Ty, NameInfo.NameBytes);
  S.addInt(CGM.Int64Ty, NameInfo.NameHash);

  if (Kind == N_CXX_TYPE_RECORD) {
    // struct n_cxx_record_type (56 bytes):
    //   { head; uint64_t base_count; int64_t bases_rel; }
    S.addInt(CGM.Int64Ty, BaseCount);
    if (BasesGV)
      S.addRelativeOffsetToPosition(CGM.Int64Ty, BasesGV, /*position=*/0);
    else
      S.addInt(CGM.Int64Ty, 0);
  } else if (Kind == N_CXX_TYPE_POINTER) {
    // struct n_cxx_pointer_type (48 bytes):
    //   { head; int64_t pointee_rel; }
    S.addRelativeOffsetToPosition(CGM.Int64Ty, PointeeTI, /*position=*/0);
  } else if (Kind == N_CXX_TYPE_MEMBER_PTR) {
    // struct n_cxx_member_ptr_type (56 bytes):
    //   { head; int64_t pointee_rel; int64_t record_rel; }
    S.addRelativeOffsetToPosition(CGM.Int64Ty, PointeeTI, /*position=*/0);
    S.addRelativeOffsetToPosition(CGM.Int64Ty, RecordTI, /*position=*/0);
  }

  // エクスポートの印を持つクラスの型の記録は、イメージの外へ出すので捨てない。
  bool IsExported = RD && RD->hasAttr<NocturneExportAttr>();
  auto Linkage = IsInternal   ? llvm::GlobalValue::InternalLinkage
                 : IsExported ? llvm::GlobalValue::WeakODRLinkage
                              : llvm::GlobalValue::LinkOnceODRLinkage;
  llvm::GlobalVariable *GV = S.finishAndCreateGlobal(
      SymName, CharUnits::fromQuantity(8), /*constant=*/true, Linkage);
  if (Declared) {
    Declared->replaceAllUsesWith(GV);
    GV->takeName(Declared);
    Declared->eraseFromParent();
  }
  GV->setUnnamedAddr(llvm::GlobalValue::UnnamedAddr::Global);
  GV->setDSOLocal(true);
  if (RD)
    CGM.setNocturneMarks(GV, RD);
  if (CGM.supportsCOMDAT() && GV->isWeakForLinker())
    GV->setComdat(CGM.getModule().getOrInsertComdat(GV->getName()));
  return GV;
}

CatchTypeInfo
NocturneCXXABI::getAddrOfCXXCatchHandlerType(QualType Ty,
                                             QualType CatchHandlerType) {
  return CatchTypeInfo{getAddrOfRTTIDescriptor(Ty), 0};
}

void NocturneCXXABI::EmitBadTypeidCall(CodeGenFunction &CGF) {
  CGF.EmitRuntimeCallOrInvoke(
         getPanicFn(CGM),
         llvm::ConstantInt::get(CGM.Int64Ty, N_CXX_PANIC_BAD_TYPEID))
      ->setDoesNotReturn();
  CGF.Builder.CreateUnreachable();
}

bool NocturneCXXABI::EmitBadCastCall(CodeGenFunction &CGF) {
  CGF.EmitRuntimeCallOrInvoke(
         getPanicFn(CGM),
         llvm::ConstantInt::get(CGM.Int64Ty, N_CXX_PANIC_BAD_CAST))
      ->setDoesNotReturn();
  CGF.Builder.CreateUnreachable();
  return true;
}

llvm::Value *NocturneCXXABI::EmitTypeid(CodeGenFunction &CGF,
                                        QualType SrcRecordTy, Address ThisPtr,
                                        llvm::Type *StdTypeInfoPtrTy) {
  // docs/nocturne-cxx-abi.md §3.1-§3.2:
  //   [vptr - 8] (&vptr[-1]) holds int64_t type_rel = &n_cxx_type - vptr.
  llvm::Value *VPtr = CGF.GetVTablePtr(ThisPtr, CGM.GlobalsInt8PtrTy,
                                       SrcRecordTy->getAsCXXRecordDecl());
  llvm::Value *TypeRelPtr = CGF.Builder.CreateInBoundsGEP(
      CGM.Int8Ty, VPtr,
      llvm::ConstantInt::getSigned(CGM.Int64Ty, VTableTypeRelByteOffset),
      "vtable.type_rel.ptr");
  llvm::Value *TypeRel = CGF.Builder.CreateAlignedLoad(
      CGM.Int64Ty, TypeRelPtr, llvm::Align(8), "vtable.type_rel");
  llvm::Value *TypeInfo =
      CGF.Builder.CreateGEP(CGM.Int8Ty, VPtr, TypeRel, "typeid");
  return CGF.Builder.CreateBitCast(TypeInfo, StdTypeInfoPtrTy);
}

llvm::Value *NocturneCXXABI::emitDynamicCastToVoid(CodeGenFunction &CGF,
                                                   Address Value,
                                                   QualType SrcRecordTy) {
  // docs/nocturne-cxx-abi.md §3.2:
  //   [vptr - 16] (&vptr[-2]) holds int64_t offset_to_top.
  llvm::Value *VPtr = CGF.GetVTablePtr(Value, CGM.GlobalsInt8PtrTy,
                                       SrcRecordTy->getAsCXXRecordDecl());
  llvm::Value *OffsetToTopPtr = CGF.Builder.CreateInBoundsGEP(
      CGM.Int8Ty, VPtr,
      llvm::ConstantInt::getSigned(CGM.Int64Ty, VTableOffsetToTopByteOffset),
      "vtable.offset_to_top.ptr");
  llvm::Value *OffsetToTop = CGF.Builder.CreateAlignedLoad(
      CGM.Int64Ty, OffsetToTopPtr, llvm::Align(8), "vtable.offset_to_top");
  return CGF.Builder.CreateInBoundsGEP(
      CGM.Int8Ty, Value.emitRawPointer(CGF), OffsetToTop, "dynamic_cast.void");
}

llvm::Value *NocturneCXXABI::emitDynamicCastCall(CodeGenFunction &CGF,
                                                 Address Value,
                                                 QualType SrcRecordTy,
                                                 QualType DestTy,
                                                 QualType DestRecordTy,
                                                 llvm::BasicBlock *CastEnd) {
  llvm::Constant *SrcRTTI = CGM.GetAddrOfRTTIDescriptor(SrcRecordTy);
  llvm::Constant *DstRTTI = CGM.GetAddrOfRTTIDescriptor(DestRecordTy);
  int64_t KnownOffset = computeNocturneCastHint(
      getContext(), SrcRecordTy->getAsCXXRecordDecl(),
      DestRecordTy->getAsCXXRecordDecl());

  // docs/nocturne-cxx-abi.md §7:
  //   4-argument n_cxx_cast(obj, src, dst, known_offset).
  llvm::Value *Args[] = {
      Value.emitRawPointer(CGF), SrcRTTI, DstRTTI,
      llvm::ConstantInt::getSigned(CGM.Int64Ty, KnownOffset),
  };
  llvm::Value *Result =
      CGF.EmitNounwindRuntimeCall(getCastFn(CGM), Args, "dynamic_cast");

  if (DestTy->isReferenceType()) {
    llvm::BasicBlock *CastNull = CGF.createBasicBlock("dynamic_cast.bad_cast");
    llvm::Value *IsNull = CGF.Builder.CreateIsNull(Result);
    CGF.Builder.CreateCondBr(IsNull, CastNull, CastEnd);
    CGF.EmitBlock(CastNull);
    EmitBadCastCall(CGF);
  }

  return Result;
}

//===----------------------------------------------------------------------===//
// Single Constructor, Single Unified Destructor, VTables & Thunks (§1.2, §3)
//===----------------------------------------------------------------------===//

bool NocturneCXXABI::NeedsVTTParameter(GlobalDecl GD) {
  // Only constructors of classes with virtual bases take the hidden
  // `const int64_t *sub_vtables` parameter.
  const auto *CD = dyn_cast<CXXConstructorDecl>(GD.getDecl());
  return CD && CD->getParent()->getNumVBases() > 0;
}

llvm::BasicBlock *
NocturneCXXABI::EmitCtorCompleteObjectHandler(CodeGenFunction &CGF,
                                              const CXXRecordDecl *RD) {
  // docs/nocturne-cxx-abi.md §1.2:
  //   sub_vtables == NULL -> complete object: execute virtual base inits.
  //   sub_vtables != NULL -> base subobject: skip virtual base inits.
  llvm::Value *SubVTables = getStructorImplicitParamValue(CGF);
  assert(SubVTables && "ctor with vbases missing sub_vtables parameter");

  llvm::Value *IsComplete =
      CGF.Builder.CreateIsNull(SubVTables, "ctor.is_complete");
  llvm::BasicBlock *InitVBasesBB = CGF.createBasicBlock("ctor.init_vbases");
  llvm::BasicBlock *SkipVBasesBB = CGF.createBasicBlock("ctor.skip_vbases");
  CGF.Builder.CreateCondBr(IsComplete, InitVBasesBB, SkipVBasesBB);
  CGF.EmitBlock(InitVBasesBB);
  return SkipVBasesBB;
}

CGCXXABI::AddedStructorArgCounts
NocturneCXXABI::buildStructorSignature(GlobalDecl GD,
                                       SmallVectorImpl<CanQualType> &ArgTys) {
  // Insert the hidden parameter immediately after 'this' (index 1).
  if (NeedsVTTParameter(GD)) {
    ArgTys.insert(ArgTys.begin() + 1,
                  getContext().getCanonicalParamType(getSubVTablesParamType()));
    return AddedStructorArgCounts::prefix(1);
  }
  if (const auto *DD = dyn_cast<CXXDestructorDecl>(GD.getDecl())) {
    if (hasDestructorModeParam(DD)) {
      ArgTys.insert(ArgTys.begin() + 1,
                    getContext().getCanonicalParamType(
                        getContext().getSizeType()));
      return AddedStructorArgCounts::prefix(1);
    }
  }
  return AddedStructorArgCounts();
}

void NocturneCXXABI::addImplicitStructorParams(CodeGenFunction &CGF,
                                               QualType &ResTy,
                                               FunctionArgList &Params) {
  const auto *MD = cast<CXXMethodDecl>(CGF.CurGD.getDecl());

  if (NeedsVTTParameter(CGF.CurGD)) {
    QualType SubVTTy = getSubVTablesParamType();
    auto *SubVTDecl = ImplicitParamDecl::Create(
        getContext(), nullptr, MD->getLocation(),
        &getContext().Idents.get("sub_vtables"), SubVTTy,
        ImplicitParamKind::CXXVTT);
    Params.insert(Params.begin() + 1, SubVTDecl);
    getStructorImplicitParamDecl(CGF) = SubVTDecl;
    return;
  }

  if (const auto *DD = dyn_cast<CXXDestructorDecl>(MD)) {
    if (hasDestructorModeParam(DD)) {
      QualType ModeTy = getContext().getSizeType();
      auto *ModeDecl = ImplicitParamDecl::Create(
          getContext(), nullptr, DD->getLocation(),
          &getContext().Idents.get("dtor_mode"), ModeTy,
          ImplicitParamKind::Other);
      Params.insert(Params.begin() + 1, ModeDecl);
      getStructorImplicitParamDecl(CGF) = ModeDecl;
    }
  }
}

void NocturneCXXABI::EmitInstanceFunctionProlog(CodeGenFunction &CGF) {
  llvm::Value *This = loadIncomingCXXThis(CGF);
  setCXXABIThisValue(CGF, This);

  if (ImplicitParamDecl *ImplicitDecl = getStructorImplicitParamDecl(CGF)) {
    getStructorImplicitParamValue(CGF) = CGF.Builder.CreateLoad(
        CGF.GetAddrOfLocalVar(ImplicitDecl), ImplicitDecl->getName());
  }

  if (HasThisReturn(CGF.CurGD))
    CGF.Builder.CreateStore(getThisValue(CGF), CGF.ReturnValue);
}

llvm::Value *NocturneCXXABI::getSubVTablesParameter(CodeGenFunction &CGF,
                                                    GlobalDecl GD,
                                                    bool ForVirtualBase,
                                                    bool Delegating) {
  if (!NeedsVTTParameter(GD))
    return nullptr;

  if (Delegating)
    return CGF.LoadCXXVTT();

  // Complete object construction passes nullptr for sub_vtables.
  if (GD.getCtorType() == Ctor_Complete)
    return llvm::ConstantPointerNull::get(CGM.GlobalsInt8PtrTy);

  // Base subobject construction (Ctor_Base): pass pointer to sub-table slice
  // (&subvt[SubVTTIndex]). Because each entry is self-relative to its own
  // slot address, sub-slices require zero adjustment.
  const CXXRecordDecl *RD =
      cast<CXXMethodDecl>(CGF.CurGD.getDecl())->getParent();
  const CXXRecordDecl *Base = cast<CXXMethodDecl>(GD.getDecl())->getParent();

  uint64_t SubVTTIndex = 0;
  if (RD != Base) {
    const ASTRecordLayout &Layout = getContext().getASTRecordLayout(RD);
    CharUnits BaseOffset = ForVirtualBase ? Layout.getVBaseClassOffset(Base)
                                          : Layout.getBaseClassOffset(Base);
    SubVTTIndex =
        CGM.getVTables().getSubVTTIndex(RD, BaseSubobject(Base, BaseOffset));
  }

  llvm::GlobalVariable *VTT = CGM.getVTables().GetAddrOfVTT(RD);
  llvm::Value *CompleteSubVTT = CGF.Builder.CreateConstInBoundsGEP2_64(
      VTT->getValueType(), VTT, 0, SubVTTIndex, "subvt.complete");

  if (NeedsVTTParameter(CGF.CurGD)) {
    llvm::Value *CurSubVTables = CGF.LoadCXXVTT();
    if (RD->isAbstract()) {
      if (SubVTTIndex == 0)
        return CurSubVTables;
      return CGF.Builder.CreateConstInBoundsGEP1_64(
          CGM.Int64Ty, CurSubVTables, SubVTTIndex, "subvt");
    }
    // If RD is being constructed as a complete object (CurSubVTables == nullptr),
    // select RD's own sub_vtables array; otherwise index CurSubVTables.
    llvm::Value *IsComplete =
        CGF.Builder.CreateIsNull(CurSubVTables, "subvt.is_null");
    llvm::Value *NestedSubVTT =
        SubVTTIndex == 0
            ? CurSubVTables
            : CGF.Builder.CreateConstGEP1_64(
                  CGM.Int64Ty, CurSubVTables, SubVTTIndex, "subvt.nested");
    return CGF.Builder.CreateSelect(IsComplete, CompleteSubVTT, NestedSubVTT,
                                    "subvt");
  }

  return CompleteSubVTT;
}

CGCXXABI::AddedStructorArgs NocturneCXXABI::getImplicitConstructorArgs(
    CodeGenFunction &CGF, const CXXConstructorDecl *D, CXXCtorType Type,
    bool ForVirtualBase, bool Delegating) {
  llvm::Value *SubVTables =
      getSubVTablesParameter(CGF, GlobalDecl(D, Type), ForVirtualBase,
                             Delegating);
  if (!SubVTables)
    return AddedStructorArgs();
  return AddedStructorArgs::prefix({{SubVTables, getSubVTablesParamType()}});
}

llvm::Value *NocturneCXXABI::getCXXDestructorImplicitParam(
    CodeGenFunction &CGF, const CXXDestructorDecl *DD, CXXDtorType Type,
    bool ForVirtualBase, bool Delegating) {
  if (!hasDestructorModeParam(DD))
    return nullptr;

  // If a delegating constructor on a class with virtual bases unwinds after
  // delegating, destroy virtual bases iff sub_vtables == nullptr (complete).
  if (Delegating && isa<CXXConstructorDecl>(CGF.CurGD.getDecl()) &&
      NeedsVTTParameter(CGF.CurGD)) {
    llvm::Value *IsComplete =
        CGF.Builder.CreateIsNull(CGF.LoadCXXVTT(), "dtor.from_ctor_complete");
    return CGF.Builder.CreateZExt(IsComplete, CGM.Int64Ty, "dtor.mode");
  }

  uint64_t Mode = N_CXX_DTOR_COMPLETE;
  switch (Type) {
  case Dtor_Base:
    Mode = N_CXX_DTOR_SUBOBJECT;
    break;
  case Dtor_Complete:
  case Dtor_Unified:
    Mode = N_CXX_DTOR_COMPLETE;
    break;
  case Dtor_Deleting:
  case Dtor_VectorDeleting:
    Mode = N_CXX_DTOR_DELETE;
    break;
  case Dtor_Comdat:
    llvm_unreachable("Nocturne ABI does not use Dtor_Comdat");
  }
  return llvm::ConstantInt::get(CGM.Int64Ty, Mode);
}

void NocturneCXXABI::EmitCXXConstructors(const CXXConstructorDecl *D) {
  // docs/nocturne-cxx-abi.md §1.2: emit a single constructor (Ctor_Complete).
  CGM.EmitGlobal(GlobalDecl(D, Ctor_Complete));
}

void NocturneCXXABI::EmitCXXDestructors(const CXXDestructorDecl *D) {
  // docs/nocturne-cxx-abi.md §1.2: emit a single unified destructor.
  CGM.EmitGlobal(GlobalDecl(D, Dtor_Unified));
}

void NocturneCXXABI::emitCXXStructor(GlobalDecl GD) {
  if (isa<CXXConstructorDecl>(GD.getDecl())) {
    CGM.codegenCXXStructor(GD.getWithCtorType(Ctor_Complete));
    return;
  }
  if (isa<CXXDestructorDecl>(GD.getDecl())) {
    CGM.codegenCXXStructor(GD.getWithDtorType(Dtor_Unified));
    return;
  }
  CGM.codegenCXXStructor(GD);
}

void NocturneCXXABI::EmitDestructorCall(CodeGenFunction &CGF,
                                        const CXXDestructorDecl *DD,
                                        CXXDtorType Type, bool ForVirtualBase,
                                        bool Delegating, Address This,
                                        QualType ThisTy) {
  GlobalDecl GD(DD, Dtor_Unified);
  llvm::Value *Mode =
      getCXXDestructorImplicitParam(CGF, DD, Type, ForVirtualBase, Delegating);
  QualType ModeTy = Mode ? getContext().getSizeType() : QualType();

  CGCallee Callee = CGCallee::forDirect(CGM.getAddrOfCXXStructor(GD), GD);
  CGF.EmitCXXDestructorCall(GD, Callee, This.emitRawPointer(CGF), ThisTy, Mode,
                            ModeTy, /*CE=*/nullptr);
}

void NocturneCXXABI::adjustCallArgsForDestructorThunk(CodeGenFunction &CGF,
                                                      GlobalDecl GD,
                                                      CallArgList &CallArgs) {
  const auto *DD = cast<CXXDestructorDecl>(GD.getDecl());
  if (hasDestructorModeParam(DD)) {
    llvm::Value *Mode = getStructorImplicitParamValue(CGF);
    assert(Mode && "destructor thunk missing mode parameter");
    CallArgs.add(RValue::get(Mode), getContext().getSizeType());
  }
}

llvm::GlobalVariable *NocturneCXXABI::getAddrOfVTable(const CXXRecordDecl *RD,
                                                      CharUnits VPtrOffset) {
  assert(VPtrOffset.isZero() &&
         "Nocturne ABI uses a single vtable group per class");

  llvm::GlobalVariable *&VTable = VTables[RD];
  if (VTable)
    return VTable;

  CGM.addDeferredVTable(RD);

  SmallString<256> Name;
  {
    llvm::raw_svector_ostream Out(Name);
    getMangleContext().mangleCXXVTable(RD, Out);
  }

  const VTableLayout &VTLayout =
      CGM.getNocturneVTableContext().getVTableLayout(RD);
  llvm::Type *VTType = CGM.getVTables().getVTableType(VTLayout);
  llvm::Align Align = CGM.getDataLayout().getABITypeAlign(VTType);

  VTable = CGM.CreateOrReplaceCXXRuntimeVariable(
      Name, VTType, llvm::GlobalValue::ExternalLinkage, Align);
  VTable->setUnnamedAddr(llvm::GlobalValue::UnnamedAddr::Global);
  CGM.setGVProperties(VTable, RD);
  return VTable;
}

void NocturneCXXABI::emitVTableDefinitions(CodeGenVTables &CGVT,
                                           const CXXRecordDecl *RD) {
  llvm::GlobalVariable *VTable = getAddrOfVTable(RD, CharUnits());
  if (!VTable->isDeclaration())
    return;

  const VTableLayout &VTLayout =
      CGM.getNocturneVTableContext().getVTableLayout(RD);
  llvm::Constant *RTTI =
      CGM.GetAddrOfRTTIDescriptor(getContext().getCanonicalTagType(RD));
  llvm::GlobalVariable::LinkageTypes Linkage = CGM.getVTableLinkage(RD);

  ConstantInitBuilder Builder(CGM);
  auto Components = Builder.beginStruct();
  CGVT.createVTableInitializer(Components, VTLayout, RTTI,
                               llvm::GlobalValue::isLocalLinkage(Linkage));
  Components.finishAndSetAsInitializer(VTable);

  VTable->setLinkage(Linkage);
  if (CGM.supportsCOMDAT() && VTable->isWeakForLinker())
    VTable->setComdat(CGM.getModule().getOrInsertComdat(VTable->getName()));

  CGM.setGVProperties(VTable, RD);
  VTable->setConstant(true);
  VTable->setDSOLocal(true);
  VTable->setUnnamedAddr(llvm::GlobalValue::UnnamedAddr::Global);

  CGM.EmitVTableTypeMetadata(RD, VTable, VTLayout);
  if (CGDebugInfo *DI = CGM.getModuleDebugInfo())
    DI->emitVTableSymbol(VTable, RD);
}

bool NocturneCXXABI::isVirtualOffsetNeededForVTableField(
    CodeGenFunction &CGF, CodeGenFunction::VPtr Vptr) {
  if (!Vptr.NearestVBase)
    return false;
  return NeedsVTTParameter(CGF.CurGD);
}

llvm::Constant *
NocturneCXXABI::getVTableAddressPoint(BaseSubobject Base,
                                      const CXXRecordDecl *VTableClass) {
  llvm::GlobalVariable *VTable = getAddrOfVTable(VTableClass, CharUnits());
  const VTableLayout &VTLayout =
      CGM.getNocturneVTableContext().getVTableLayout(VTableClass);
  VTableLayout::AddressPointLocation AP = VTLayout.getAddressPoint(Base);

  llvm::Constant *Indices[] = {
      llvm::ConstantInt::get(CGM.Int32Ty, 0),
      llvm::ConstantInt::get(CGM.Int32Ty, AP.VTableIndex),
      llvm::ConstantInt::get(CGM.Int32Ty, AP.AddressPointIndex),
  };

  unsigned ComponentSize =
      CGM.getDataLayout().getTypeAllocSize(CGM.getVTableComponentType());
  unsigned VTableSize = CGM.getDataLayout().getTypeAllocSize(
      cast<llvm::StructType>(VTable->getValueType())
          ->getElementType(AP.VTableIndex));
  unsigned Offset = ComponentSize * AP.AddressPointIndex;
  llvm::ConstantRange InRange(
      llvm::APInt(32, -static_cast<int64_t>(Offset), /*isSigned=*/true),
      llvm::APInt(32, static_cast<int64_t>(VTableSize - Offset),
                  /*isSigned=*/true));

  return llvm::ConstantExpr::getGetElementPtr(
      VTable->getValueType(), VTable, Indices, /*InBounds=*/true, InRange);
}

llvm::Value *NocturneCXXABI::getVTableAddressPointInStructor(
    CodeGenFunction &CGF, const CXXRecordDecl *VTableClass, BaseSubobject Base,
    const CXXRecordDecl *NearestVBase) {
  llvm::Constant *CompleteVTable = getVTableAddressPoint(Base, VTableClass);

  if ((Base.getBase()->getNumVBases() || NearestVBase != nullptr) &&
      NeedsVTTParameter(CGF.CurGD)) {
    llvm::Value *SubVTables = CGF.LoadCXXVTT();
    uint64_t Index = (Base.getBase() == VTableClass)
                         ? 0
                         : CGM.getVTables().getSecondaryVirtualPointerIndex(
                               VTableClass, Base);

    // docs/nocturne-cxx-abi.md §1.2, §3.2:
    //   sub_vtables is `const int64_t *`, where each entry is a 64-bit
    //   self-relative offset: target_vptr = (&sub_vtables[i]) + sub_vtables[i].
    if (VTableClass->isAbstract()) {
      llvm::Value *Slot = CGF.Builder.CreateConstInBoundsGEP1_64(
          CGM.Int64Ty, SubVTables, Index, "subvt.slot");
      llvm::Value *Rel = CGF.Builder.CreateAlignedLoad(
          CGM.Int64Ty, Slot, llvm::Align(8), "subvt.rel");
      return CGF.Builder.CreateGEP(CGM.Int8Ty, Slot, Rel, "vtable.sub");
    }

    // Complete object construction passes sub_vtables == nullptr; base
    // subobject construction passes a non-null sub_vtables array.
    llvm::Value *IsComplete =
        CGF.Builder.CreateIsNull(SubVTables, "subvt.is_null");
    llvm::BasicBlock *LoadSubVTBB = CGF.createBasicBlock("vtable.subvt");
    llvm::BasicBlock *DoneBB = CGF.createBasicBlock("vtable.done");
    llvm::BasicBlock *OriginBB = CGF.Builder.GetInsertBlock();
    CGF.Builder.CreateCondBr(IsComplete, DoneBB, LoadSubVTBB);

    CGF.EmitBlock(LoadSubVTBB);
    llvm::Value *Slot = CGF.Builder.CreateConstInBoundsGEP1_64(
        CGM.Int64Ty, SubVTables, Index, "subvt.slot");
    llvm::Value *Rel = CGF.Builder.CreateAlignedLoad(
        CGM.Int64Ty, Slot, llvm::Align(8), "subvt.rel");
    llvm::Value *SubVT =
        CGF.Builder.CreateGEP(CGM.Int8Ty, Slot, Rel, "vtable.sub");
    CGF.EmitBranch(DoneBB);

    CGF.EmitBlock(DoneBB);
    llvm::PHINode *PHI =
        CGF.Builder.CreatePHI(CompleteVTable->getType(), 2, "vtable");
    PHI->addIncoming(CompleteVTable, OriginBB);
    PHI->addIncoming(SubVT, LoadSubVTBB);
    return PHI;
  }

  return CompleteVTable;
}

void NocturneCXXABI::emitVirtualInheritanceTables(const CXXRecordDecl *RD) {
  CodeGenVTables &CGVT = CGM.getVTables();
  llvm::GlobalVariable *VTT = CGVT.GetAddrOfVTT(RD);
  if (!VTT->isDeclaration())
    return;
  CGVT.EmitVTTDefinition(VTT, CGM.getVTableLinkage(RD), RD);
}

std::pair<llvm::Value *, const CXXRecordDecl *>
NocturneCXXABI::LoadVTablePtr(CodeGenFunction &CGF, Address This,
                              const CXXRecordDecl *RD) {
  return {CGF.GetVTablePtr(This, CGM.GlobalsInt8PtrTy, RD), RD};
}

CGCallee NocturneCXXABI::getVirtualFunctionPointer(CodeGenFunction &CGF,
                                                   GlobalDecl GD, Address This,
                                                   llvm::Type *Ty,
                                                   SourceLocation Loc) {
  // docs/nocturne-cxx-abi.md §3.1-§3.2:
  //   vptr = *(const int64_t *const *)this  // points to methods[0]
  //   fn   = (const uint8_t *)vptr + vptr[slot]
  if (const auto *DD = dyn_cast<CXXDestructorDecl>(GD.getDecl()))
    GD = GlobalDecl(DD, Dtor_Unified);

  const auto *MD = cast<CXXMethodDecl>(GD.getDecl());
  llvm::Value *VTable =
      CGF.GetVTablePtr(This, CGM.GlobalsInt8PtrTy, MD->getParent());
  uint64_t Slot = CGM.getNocturneVTableContext().getMethodVTableSlot(GD);

  llvm::Value *SlotPtr = CGF.Builder.CreateConstInBoundsGEP1_64(
      CGM.Int64Ty, VTable, Slot, "vfn.slot");
  llvm::LoadInst *Rel = CGF.Builder.CreateAlignedLoad(
      CGM.Int64Ty, SlotPtr, llvm::Align(8), "vfn.rel");
  if (CGM.getCodeGenOpts().StrictVTablePointers)
    CGM.DecorateInstructionWithInvariantGroup(Rel, MD->getParent());

  llvm::Value *VFunc =
      CGF.Builder.CreateGEP(CGM.Int8Ty, VTable, Rel, "vfn");
  return CGCallee(GD, VFunc);
}

llvm::Value *NocturneCXXABI::GetVirtualBaseClassOffset(
    CodeGenFunction &CGF, Address This, const CXXRecordDecl *ClassDecl,
    const CXXRecordDecl *BaseClassDecl) {
  // docs/nocturne-cxx-abi.md §3.2:
  //   1-load inline vbase offset at negative byte offset from vptr.
  llvm::Value *VPtr =
      CGF.GetVTablePtr(This, CGM.GlobalsInt8PtrTy, ClassDecl);
  CharUnits VBaseOffsetOffset =
      CGM.getNocturneVTableContext().getVirtualBaseOffsetOffset(ClassDecl,
                                                                BaseClassDecl);
  llvm::Value *OffsetPtr = CGF.Builder.CreateInBoundsGEP(
      CGM.Int8Ty, VPtr,
      llvm::ConstantInt::getSigned(CGM.Int64Ty,
                                   VBaseOffsetOffset.getQuantity()),
      "vbase.offset.ptr");
  return CGF.Builder.CreateAlignedLoad(CGM.Int64Ty, OffsetPtr, llvm::Align(8),
                                       "vbase.offset");
}

llvm::Value *NocturneCXXABI::EmitVirtualDestructorCall(
    CodeGenFunction &CGF, const CXXDestructorDecl *Dtor, CXXDtorType DtorType,
    Address This, DeleteOrMemberCallExpr E, llvm::CallBase **CallOrInvoke) {
  auto *CE = dyn_cast<const CXXMemberCallExpr *>(E);
  auto *D = dyn_cast<const CXXDeleteExpr *>(E);
  assert((CE != nullptr) ^ (D != nullptr));
  assert(CE == nullptr || CE->arguments().empty());
  assert(DtorType == Dtor_Deleting || DtorType == Dtor_Complete);

  GlobalDecl GD(Dtor, Dtor_Unified);
  const CGFunctionInfo *FInfo =
      &CGM.getTypes().arrangeCXXStructorDeclaration(GD);
  llvm::FunctionType *Ty = CGM.getTypes().GetFunctionType(*FInfo);
  CGCallee Callee = CGCallee::forVirtual(CE, GD, This, Ty);
  QualType ThisTy = D ? D->getDestroyedType() : CE->getObjectType();

  uint64_t ModeVal =
      (DtorType == Dtor_Deleting) ? N_CXX_DTOR_DELETE : N_CXX_DTOR_COMPLETE;
  llvm::Value *Mode = llvm::ConstantInt::get(CGM.Int64Ty, ModeVal);
  QualType ModeTy = getContext().getSizeType();

  CGF.EmitCXXDestructorCall(GD, Callee, This.emitRawPointer(CGF), ThisTy, Mode,
                            ModeTy, /*CE=*/nullptr, CallOrInvoke);
  return nullptr;
}

void NocturneCXXABI::setThunkLinkage(llvm::Function *Thunk, bool ForVTable,
                                     GlobalDecl GD, bool ReturnAdjustment) {
  // Nocturne has no key functions: emit externally visible thunks as
  // LinkOnceODRLinkage so NOS_SYM_REPEATABLE deduplicates them cleanly.
  if (!Thunk->hasLocalLinkage())
    Thunk->setLinkage(llvm::GlobalValue::LinkOnceODRLinkage);
}

llvm::Value *NocturneCXXABI::performThisAdjustment(
    CodeGenFunction &CGF, Address This, const CXXRecordDecl *UnadjustedClass,
    const ThunkInfo &TI) {
  // docs/nocturne-cxx-abi.md §3.2:
  //   1. Non-virtual adjustment: V += TI.This.NonVirtual
  //   2. Virtual adjustment (if VCallOffset != 0, negative byte offset from vptr):
  //      vptr = *(const int64_t *const *)V
  //      V   += *(const int64_t *)((const uint8_t *)vptr + VCallOffset)
  llvm::Value *V = This.emitRawPointer(CGF);
  int64_t NonVirtual = TI.This.NonVirtual;
  int64_t VCallOffset = TI.This.Virtual.Nocturne.VCallOffset;

  if (NonVirtual)
    V = CGF.Builder.CreateInBoundsGEP(
        CGF.Int8Ty, V, llvm::ConstantInt::getSigned(CGM.Int64Ty, NonVirtual));

  if (VCallOffset) {
    llvm::LoadInst *VPtr = CGF.Builder.CreateAlignedLoad(
        CGM.GlobalsInt8PtrTy, V, CGF.getPointerAlign(), "vtable");
    CGM.DecorateInstructionWithTBAA(
        VPtr, CGM.getTBAAVTablePtrAccessInfo(CGM.GlobalsInt8PtrTy));
    llvm::Value *AdjPtr = CGF.Builder.CreateInBoundsGEP(
        CGM.Int8Ty, VPtr,
        llvm::ConstantInt::getSigned(CGM.Int64Ty, VCallOffset),
        "vcall.adj.ptr");
    llvm::Value *Adj = CGF.Builder.CreateAlignedLoad(
        CGM.Int64Ty, AdjPtr, llvm::Align(8), "vcall.adj");
    V = CGF.Builder.CreateGEP(CGF.Int8Ty, V, Adj);
  }

  return V;
}

llvm::Value *NocturneCXXABI::performReturnAdjustment(
    CodeGenFunction &CGF, Address Ret, const CXXRecordDecl *UnadjustedClass,
    const ReturnAdjustment &RA) {
  // docs/nocturne-cxx-abi.md §3.2:
  //   1. Virtual adjustment (if VBaseOffset != 0, negative byte offset from vptr):
  //      vptr = *(const int64_t *const *)V
  //      V   += *(const int64_t *)((const uint8_t *)vptr + VBaseOffset)
  //   2. Non-virtual adjustment: V += RA.NonVirtual
  llvm::Value *V = Ret.emitRawPointer(CGF);
  int64_t NonVirtual = RA.NonVirtual;
  int64_t VBaseOffset = RA.Virtual.Nocturne.VBaseOffset;

  if (VBaseOffset) {
    llvm::LoadInst *VPtr = CGF.Builder.CreateAlignedLoad(
        CGM.GlobalsInt8PtrTy, V, CGF.getPointerAlign(), "vtable");
    CGM.DecorateInstructionWithTBAA(
        VPtr, CGM.getTBAAVTablePtrAccessInfo(CGM.GlobalsInt8PtrTy));
    llvm::Value *OffPtr = CGF.Builder.CreateInBoundsGEP(
        CGM.Int8Ty, VPtr,
        llvm::ConstantInt::getSigned(CGM.Int64Ty, VBaseOffset),
        "vbase.off.ptr");
    llvm::Value *Off = CGF.Builder.CreateAlignedLoad(
        CGM.Int64Ty, OffPtr, llvm::Align(8), "vbase.off");
    V = CGF.Builder.CreateGEP(CGF.Int8Ty, V, Off);
  }

  if (NonVirtual)
    V = CGF.Builder.CreateInBoundsGEP(
        CGF.Int8Ty, V, llvm::ConstantInt::getSigned(CGM.Int64Ty, NonVirtual));

  return V;
}

//===----------------------------------------------------------------------===//
// 16-Byte Self-Describing Array Header (docs/nocturne-cxx-abi.md §6.2)
//===----------------------------------------------------------------------===//

CharUnits NocturneCXXABI::getArrayCookieSizeImpl(QualType ElementType) {
  return std::max(CharUnits::fromQuantity(16),
                  getContext().getTypeAlignInChars(ElementType));
}

Address NocturneCXXABI::InitializeArrayCookie(CodeGenFunction &CGF,
                                              Address NewPtr,
                                              llvm::Value *NumElements,
                                              const CXXNewExpr *E,
                                              QualType ElementType) {
  assert(requiresArrayCookie(E));
  CharUnits CookieSize = getArrayCookieSizeImpl(ElementType);

  NewPtr = NewPtr.withElementType(CGF.Int8Ty);
  Address ElementPtr =
      CGF.Builder.CreateConstInBoundsByteGEP(NewPtr, CookieSize);

  // struct n_cxx_array_header { uint64_t count; uint64_t header_bytes; }
  // stored immediately before element 0 at (uint8_t *)ElementPtr - 16.
  Address CountPtr = CGF.Builder
                         .CreateConstInBoundsByteGEP(
                             ElementPtr, -CharUnits::fromQuantity(16))
                         .withElementType(CGM.Int64Ty);
  Address HeaderBytesPtr = CGF.Builder
                               .CreateConstInBoundsByteGEP(
                                   ElementPtr, -CharUnits::fromQuantity(8))
                               .withElementType(CGM.Int64Ty);

  llvm::Value *Count64 =
      CGF.Builder.CreateZExtOrTrunc(NumElements, CGM.Int64Ty);
  CGF.Builder.CreateStore(Count64, CountPtr);
  CGF.Builder.CreateStore(
      llvm::ConstantInt::get(CGM.Int64Ty, CookieSize.getQuantity()),
      HeaderBytesPtr);

  return ElementPtr;
}

void NocturneCXXABI::ReadArrayCookie(CodeGenFunction &CGF, Address Ptr,
                                     const CXXDeleteExpr *E,
                                     QualType ElementType,
                                     llvm::Value *&NumElements,
                                     llvm::Value *&AllocPtr,
                                     CharUnits &CookieSize) {
  Ptr = Ptr.withElementType(CGF.Int8Ty);

  if (!requiresArrayCookie(E, ElementType)) {
    AllocPtr = Ptr.emitRawPointer(CGF);
    NumElements = nullptr;
    CookieSize = CharUnits::Zero();
    return;
  }

  CookieSize = getArrayCookieSizeImpl(ElementType);

  // Read { count, header_bytes } from (uint8_t *)Ptr - 16 and compute
  // AllocPtr = (uint8_t *)Ptr - header_bytes.
  Address CountPtr = CGF.Builder
                         .CreateConstInBoundsByteGEP(
                             Ptr, -CharUnits::fromQuantity(16))
                         .withElementType(CGM.Int64Ty);
  Address HeaderBytesPtr = CGF.Builder
                               .CreateConstInBoundsByteGEP(
                                   Ptr, -CharUnits::fromQuantity(8))
                               .withElementType(CGM.Int64Ty);

  NumElements = CGF.Builder.CreateLoad(CountPtr, "array.count");
  llvm::Value *HeaderBytes =
      CGF.Builder.CreateLoad(HeaderBytesPtr, "array.header_bytes");
  llvm::Value *NegHeaderBytes =
      CGF.Builder.CreateNeg(HeaderBytes, "array.neg_header_bytes");
  AllocPtr = CGF.Builder.CreateInBoundsGEP(
      CGF.Int8Ty, Ptr.emitRawPointer(CGF), NegHeaderBytes, "array.alloc_ptr");
}

llvm::Value *NocturneCXXABI::readArrayCookieImpl(CodeGenFunction &CGF,
                                                 Address AllocPtr,
                                                 CharUnits CookieSize) {
  // Fallback if base ReadArrayCookie overload is invoked directly.
  Address CountPtr = CGF.Builder
                         .CreateConstInBoundsByteGEP(
                             AllocPtr.withElementType(CGF.Int8Ty),
                             CookieSize - CharUnits::fromQuantity(16))
                         .withElementType(CGM.Int64Ty);
  return CGF.Builder.CreateLoad(CountPtr, "array.count");
}

//===----------------------------------------------------------------------===//
// 64-bit Atomic Static Local Gates & Finalizers (docs/nocturne-cxx-abi.md §6-7)
//===----------------------------------------------------------------------===//

void NocturneCXXABI::EmitGuardedInit(CodeGenFunction &CGF, const VarDecl &D,
                                     llvm::GlobalVariable *Var,
                                     bool PerformInit) {
  CGBuilderTy &Builder = CGF.Builder;

  // Obtain or create the 64-bit initialization gate (N!gate:<path>).
  llvm::GlobalVariable *Gate = CGM.getStaticLocalDeclGuardAddress(&D);
  if (!Gate) {
    SmallString<256> GateName;
    {
      llvm::raw_svector_ostream Out(GateName);
      getMangleContext().mangleStaticGuardVariable(&D, Out);
    }

    Gate = new llvm::GlobalVariable(
        CGM.getModule(), CGM.Int64Ty, /*isConstant=*/false, Var->getLinkage(),
        llvm::ConstantInt::get(CGM.Int64Ty, 0), GateName.str());
    Gate->setAlignment(llvm::Align(8));
    Gate->setVisibility(Var->getVisibility());
    Gate->setDSOLocal(Var->isDSOLocal());
    if (D.getTLSKind()) {
      Gate->setThreadLocal(true);
      Gate->setThreadLocalMode(Var->getThreadLocalMode());
    }
    if (CGM.supportsCOMDAT() && Gate->isWeakForLinker())
      Gate->setComdat(CGM.getModule().getOrInsertComdat(Gate->getName()));

    CGM.setStaticLocalDeclGuardAddress(&D, Gate);
  }

  Address GateAddr(Gate, CGM.Int64Ty, CharUnits::fromQuantity(8));
  llvm::ConstantInt *DoneVal = llvm::ConstantInt::get(CGM.Int64Ty, 1);

  bool Threads =
      !D.getTLSKind() && getContext().getLangOpts().ThreadsafeStatics;

  // Fast path (docs/nocturne-cxx-abi.md §6.1):
  //   if (atomic_load_acquire(gate) != 1) { ... }
  llvm::LoadInst *GateLoad = Builder.CreateLoad(GateAddr, "gate.val");
  if (Threads)
    GateLoad->setAtomic(llvm::AtomicOrdering::Acquire);

  llvm::Value *IsUninit =
      Builder.CreateICmpNE(GateLoad, DoneVal, "gate.uninitialized");

  llvm::BasicBlock *InitCheckBB = CGF.createBasicBlock("init.check");
  llvm::BasicBlock *EndBB = CGF.createBasicBlock("init.end");

  CGF.EmitCXXGuardedInitBranch(IsUninit, InitCheckBB, EndBB,
                               CodeGenFunction::GuardKind::VariableGuard, &D);
  CGF.EmitBlock(InitCheckBB);

  if (Threads) {
    // Slow path: call uint64_t n_once_enter(uint64_t *gate).
    llvm::CallInst *EnterRes =
        CGF.EmitNounwindRuntimeCall(getOnceEnterFn(CGM), Gate);
    llvm::Value *ShouldInit = Builder.CreateICmpNE(
        EnterRes, llvm::ConstantInt::get(CGM.Int64Ty, 0), "gate.acquired");

    llvm::BasicBlock *InitBB = CGF.createBasicBlock("init");
    Builder.CreateCondBr(ShouldInit, InitBB, EndBB);
    CGF.EmitBlock(InitBB);

    // Abort gate via n_once_leave(gate, 0) if initialization throws.
    CGF.EHStack.pushCleanup<CallOnceAbort>(EHCleanup, Gate);
    EHScopeStack::stable_iterator Cleanup = CGF.EHStack.stable_begin();

    CGF.EmitCXXGlobalVarDeclInit(D, Var, PerformInit);

    CGF.DeactivateCleanupBlock(Cleanup, EnterRes);
    if (CGF.HaveInsertPoint()) {
      llvm::Value *LeaveArgs[] = {Gate, DoneVal};
      CGF.EmitNounwindRuntimeCall(getOnceLeaveFn(CGM), LeaveArgs);
      CGF.EmitBranch(EndBB);
    }
  } else {
    CGF.EmitCXXGlobalVarDeclInit(D, Var, PerformInit);
    if (CGF.HaveInsertPoint()) {
      Builder.CreateStore(DoneVal, GateAddr);
      CGF.EmitBranch(EndBB);
    }
  }

  CGF.EmitBlock(EndBB);
}

void NocturneCXXABI::registerGlobalDtor(CodeGenFunction &CGF, const VarDecl &D,
                                        llvm::FunctionCallee Dtor,
                                        llvm::Constant *Addr) {
  // docs/nocturne-cxx-abi.md §7, docs/nos.md §3.7:
  //   int n_atexit(void (*fn)(void *), void *arg);
  //   int n_thread_atexit(void (*fn)(void *), void *arg);
  llvm::Constant *DtorFn = getSingleArgCompleteDtor(Dtor);

  llvm::Type *ArgTys[] = {CGM.Int8PtrTy, CGM.Int8PtrTy};
  llvm::FunctionType *FTy =
      llvm::FunctionType::get(CGM.IntTy, ArgTys, /*isVarArg=*/false);

  StringRef FnName = D.getTLSKind() ? "n_thread_atexit" : "n_atexit";
  llvm::FunctionCallee AtExitFn = CGM.CreateRuntimeFunction(
      FTy, FnName,
      llvm::AttributeList::get(CGM.getLLVMContext(),
                               llvm::AttributeList::FunctionIndex,
                               llvm::Attribute::NoUnwind));

  llvm::Value *Args[] = {DtorFn, Addr};
  CGF.EmitNounwindRuntimeCall(AtExitFn, Args);
}

//===----------------------------------------------------------------------===//
// Thread-Local Initialization & Wrapper Functions (docs/nocturne-cxx-abi.md §5)
//===----------------------------------------------------------------------===//

llvm::Function *
NocturneCXXABI::getOrCreateThreadLocalWrapper(const VarDecl *VD) {
  SmallString<256> WrapperName;
  {
    llvm::raw_svector_ostream Out(WrapperName);
    getNocturneMangleContext().mangleThreadLocalWrapper(VD, Out);
  }

  if (llvm::Value *V = CGM.getModule().getNamedValue(WrapperName))
    return cast<llvm::Function>(V);

  QualType RetQT = VD->getType();
  if (RetQT->isReferenceType())
    RetQT = RetQT.getNonReferenceType();

  const CGFunctionInfo &FI = CGM.getTypes().arrangeBuiltinFunctionDeclaration(
      getContext().getPointerType(RetQT), FunctionArgList());
  llvm::FunctionType *FnTy = CGM.getTypes().GetFunctionType(FI);

  llvm::GlobalValue::LinkageTypes Linkage;
  if (!VD->hasDefinition()) {
    Linkage = llvm::GlobalValue::ExternalLinkage;
  } else {
    llvm::GlobalValue::LinkageTypes VarLinkage =
        CGM.getLLVMLinkageVarDefinition(VD);
    if (llvm::GlobalValue::isLocalLinkage(VarLinkage))
      Linkage = VarLinkage;
    else if (llvm::GlobalValue::isDiscardableIfUnused(VarLinkage))
      Linkage = llvm::GlobalValue::LinkOnceODRLinkage;
    else
      Linkage = llvm::GlobalValue::WeakODRLinkage;
  }

  llvm::Function *Wrapper = llvm::Function::Create(
      FnTy, Linkage, WrapperName.str(), &CGM.getModule());
  if (CGM.supportsCOMDAT() && Wrapper->isWeakForLinker())
    Wrapper->setComdat(CGM.getModule().getOrInsertComdat(Wrapper->getName()));

  CGM.SetLLVMFunctionAttributes(GlobalDecl(), FI, Wrapper, /*IsThunk=*/false);
  ThreadWrappers.push_back({VD, Wrapper});
  return Wrapper;
}

void NocturneCXXABI::EmitThreadLocalInitFuncs(
    CodeGenModule &CGM, ArrayRef<const VarDecl *> CXXThreadLocals,
    ArrayRef<llvm::Function *> CXXThreadLocalInits,
    ArrayRef<const VarDecl *> CXXThreadLocalInitVars) {
  llvm::Function *InitFunc = nullptr;

  llvm::SmallVector<llvm::Function *, 8> OrderedInits;
  llvm::SmallDenseMap<const VarDecl *, llvm::Function *> UnorderedInits;
  for (unsigned I = 0; I != CXXThreadLocalInits.size(); ++I) {
    if (isTemplateInstantiation(
            CXXThreadLocalInitVars[I]->getTemplateSpecializationKind()))
      UnorderedInits[CXXThreadLocalInitVars[I]->getCanonicalDecl()] =
          CXXThreadLocalInits[I];
    else
      OrderedInits.push_back(CXXThreadLocalInits[I]);
  }

  if (!OrderedInits.empty()) {
    llvm::FunctionType *FTy =
        llvm::FunctionType::get(CGM.VoidTy, /*isVarArg=*/false);
    const CGFunctionInfo &FI = CGM.getTypes().arrangeNullaryFunction();
    InitFunc = CGM.CreateGlobalInitOrCleanUpFunction(
        FTy, "__nocturne_tls_init", FI, SourceLocation(), /*TLS=*/true);

    llvm::GlobalVariable *Guard = new llvm::GlobalVariable(
        CGM.getModule(), CGM.Int64Ty, /*isConstant=*/false,
        llvm::GlobalVariable::InternalLinkage,
        llvm::ConstantInt::get(CGM.Int64Ty, 0), "__nocturne_tls_guard");
    Guard->setThreadLocal(true);
    Guard->setThreadLocalMode(CGM.GetDefaultLLVMTLSModel());
    CharUnits GuardAlign = CharUnits::fromQuantity(8);
    Guard->setAlignment(GuardAlign.getAsAlign());

    CodeGenFunction(CGM).GenerateCXXGlobalInitFunc(
        InitFunc, OrderedInits,
        ConstantAddress(Guard, CGM.Int64Ty, GuardAlign));
  }

  // Proactively emit thread wrappers for all non-discardable thread_local
  // definitions in this TU so external declarations in other TUs can call
  // N!tls_get:<path> directly.
  for (const VarDecl *VD : CXXThreadLocals) {
    if (VD->hasDefinition() &&
        !isDiscardableGVALinkage(getContext().GetGVALinkageForVariable(VD))) {
      getOrCreateThreadLocalWrapper(VD);
    }
  }

  llvm::LLVMContext &Ctx = CGM.getLLVMContext();
  llvm::FunctionType *InitFnTy =
      llvm::FunctionType::get(CGM.VoidTy, /*isVarArg=*/false);

  for (auto [VD, Wrapper] : ThreadWrappers) {
    if (!VD->hasDefinition()) {
      Wrapper->setLinkage(llvm::GlobalValue::ExternalLinkage);
      continue;
    }

    if (!Wrapper->empty())
      continue;

    auto *Var = cast<llvm::GlobalVariable>(CGM.GetAddrOfGlobalVar(VD));
    CGM.SetLLVMFunctionAttributesForDefinition(nullptr, Wrapper);
    Wrapper->setDSOLocal(true);

    llvm::Function *InitToCall = nullptr;
    if (usesThreadWrapperFunction(VD)) {
      InitToCall =
          isTemplateInstantiation(VD->getTemplateSpecializationKind())
              ? UnorderedInits.lookup(VD->getCanonicalDecl())
              : InitFunc;

      // Also expose N!tls_init:<path> when a dynamic initializer exists.
      if (InitToCall) {
        SmallString<256> InitFnName;
        {
          llvm::raw_svector_ostream Out(InitFnName);
          getNocturneMangleContext().mangleThreadLocalInit(VD, Out);
        }
        if (!CGM.getModule().getNamedValue(InitFnName)) {
          auto InitLinkage =
              llvm::GlobalValue::isLocalLinkage(Var->getLinkage())
                  ? llvm::GlobalValue::InternalLinkage
                  : llvm::GlobalValue::LinkOnceODRLinkage;
          llvm::Function *InitStub = llvm::Function::Create(
              InitFnTy, InitLinkage, InitFnName.str(), &CGM.getModule());
          if (CGM.supportsCOMDAT() && InitStub->isWeakForLinker())
            InitStub->setComdat(
                CGM.getModule().getOrInsertComdat(InitStub->getName()));
          InitStub->setDSOLocal(true);
          llvm::BasicBlock *StubBB = llvm::BasicBlock::Create(Ctx, "", InitStub);
          CGBuilderTy StubBuilder(CGM, StubBB);
          StubBuilder.CreateCall(InitFnTy, InitToCall);
          StubBuilder.CreateRetVoid();
        }
      }
    }

    llvm::BasicBlock *Entry = llvm::BasicBlock::Create(Ctx, "", Wrapper);
    CGBuilderTy Builder(CGM, Entry);
    if (InitToCall)
      Builder.CreateCall(InitFnTy, InitToCall);

    llvm::Value *Val = Builder.CreateThreadLocalAddress(Var);
    if (VD->getType()->isReferenceType()) {
      CharUnits Align = CGM.getContext().getDeclAlign(VD);
      Val = Builder.CreateAlignedLoad(Var->getValueType(), Val, Align);
    }
    Val = Builder.CreateAddrSpaceCast(Val, Wrapper->getReturnType());
    Builder.CreateRet(Val);
  }
}

LValue NocturneCXXABI::EmitThreadLocalVarDeclLValue(CodeGenFunction &CGF,
                                                    const VarDecl *VD,
                                                    QualType LValType) {
  (void)CGF.CGM.GetAddrOfGlobalVar(VD);
  llvm::Function *Wrapper = getOrCreateThreadLocalWrapper(VD);
  llvm::CallInst *CallVal =
      CGF.Builder.CreateCall(Wrapper, {}, CGF.getBundlesForFunclet(Wrapper));
  CallVal->setCallingConv(Wrapper->getCallingConv());

  if (VD->getType()->isReferenceType())
    return CGF.MakeNaturalAlignAddrLValue(CallVal, LValType);
  return CGF.MakeAddrLValue(CallVal, LValType,
                            CGF.getContext().getDeclAlign(VD),
                            AlignmentSource::Decl);
}

//===----------------------------------------------------------------------===//
// Factory
//===----------------------------------------------------------------------===//

CGCXXABI *clang::CodeGen::CreateNocturneCXXABI(CodeGenModule &CGM) {
  return new NocturneCXXABI(CGM);
}
