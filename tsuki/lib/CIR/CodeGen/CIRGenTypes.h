//===--- CIRGenTypes.h - Type translation for CIR CodeGen -------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This is the code that handles AST -> CIR type lowering.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_LIB_CODEGEN_CODEGENTYPES_H
#define LLVM_TSUKI_LIB_CODEGEN_CODEGENTYPES_H

#include "ABIInfo.h"
#include "CIRGenFunctionInfo.h"
#include "CIRGenRecordLayout.h"

#include "tsuki/AST/DeclCXX.h"
#include "tsuki/AST/Type.h"
#include "tsuki/Basic/ABI.h"
#include "tsuki/CIR/Dialect/IR/CIRTypes.h"

#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/SmallPtrSet.h"

namespace tsuki {
class ASTContext;
class FunctionType;
class GlobalDecl;
class QualType;
class TargetInfo;
class Type;
} // namespace tsuki

namespace mlir {
class Type;
}

namespace tsuki::CIRGen {

class CallArgList;
class CIRGenBuilderTy;
class CIRGenCXXABI;
class CIRGenModule;

/// This class organizes the cross-module state that is used while lowering
/// AST types to CIR types.
class CIRGenTypes {
  CIRGenModule &cgm;
  tsuki::ASTContext &astContext;
  CIRGenBuilderTy &builder;
  CIRGenCXXABI &theCXXABI;

  const ABIInfo &theABIInfo;

  /// Contains the CIR type for any converted RecordDecl.
  llvm::DenseMap<const tsuki::Type *, std::unique_ptr<CIRGenRecordLayout>>
      cirGenRecordLayouts;

  /// Contains the CIR type for any converted RecordDecl
  llvm::DenseMap<const tsuki::Type *, cir::RecordType> recordDeclTypes;

  /// Hold memoized CIRGenFunctionInfo results
  llvm::FoldingSet<CIRGenFunctionInfo> functionInfos;

  /// This set keeps track of records that we're currently converting to a CIR
  /// type. For example, when converting:
  /// struct A { struct B { int x; } } when processing 'x', the 'A' and 'B'
  /// types will be in this set.
  llvm::SmallPtrSet<const tsuki::Type *, 4> recordsBeingLaidOut;

  llvm::SmallVector<const tsuki::RecordDecl *, 8> deferredRecords;

  /// Cache of record type keys known to be safe to convert (i.e.,
  /// isSafeToConvert returned true). Cleared whenever recordsBeingLaidOut
  /// changes, since the safety result depends on which records are currently
  /// being laid out.
  llvm::DenseSet<const tsuki::Type *> safeToConvertCache;

  /// Heper for convertType.
  mlir::Type convertFunctionTypeInternal(tsuki::QualType ft);

public:
  CIRGenTypes(CIRGenModule &cgm);
  ~CIRGenTypes();

  CIRGenBuilderTy &getBuilder() const { return builder; }
  CIRGenModule &getCGModule() const { return cgm; }

  /// Utility to check whether a function type can be converted to a CIR type
  /// (i.e. doesn't depend on an incomplete tag type).
  bool isFuncTypeConvertible(const tsuki::FunctionType *ft);
  bool isFuncParamTypeConvertible(tsuki::QualType type);

  /// Derives the 'this' type for CIRGen purposes, i.e. ignoring method CVR
  /// qualification.
  tsuki::CanQualType deriveThisType(const tsuki::CXXRecordDecl *rd,
                                    const tsuki::CXXMethodDecl *md);

  /// This map of tsuki::Type to mlir::Type (which includes CIR type) is a
  /// cache of types that have already been processed.
  using TypeCacheTy = llvm::DenseMap<const tsuki::Type *, mlir::Type>;
  TypeCacheTy typeCache;

  mlir::MLIRContext &getMLIRContext() const;
  tsuki::ASTContext &getASTContext() const { return astContext; }

  bool isRecordLayoutComplete(const tsuki::Type *ty) const;
  bool noRecordsBeingLaidOut() const { return recordsBeingLaidOut.empty(); }
  bool isRecordBeingLaidOut(const tsuki::Type *ty) const {
    return recordsBeingLaidOut.count(ty);
  }

  /// Check if a record type key is in the safe-to-convert cache.
  bool isCachedSafeToConvert(const tsuki::Type *key) const {
    return safeToConvertCache.count(key);
  }

  /// Add a record type key to the safe-to-convert cache.
  void cacheSafeToConvert(const tsuki::Type *key) {
    safeToConvertCache.insert(key);
  }

  const ABIInfo &getABIInfo() const { return theABIInfo; }

  /// Convert a Tsuki type into a mlir::Type.
  mlir::Type convertType(tsuki::QualType type);

  mlir::Type convertRecordDeclType(const tsuki::RecordDecl *recordDecl);

  std::unique_ptr<CIRGenRecordLayout>
  computeRecordLayout(const tsuki::RecordDecl *rd, cir::RecordType *ty);

  std::string getRecordTypeName(const tsuki::RecordDecl *,
                                llvm::StringRef suffix);

  const CIRGenRecordLayout &getCIRGenRecordLayout(const tsuki::RecordDecl *rd);

  /// Convert type T into an mlir::Type. This differs from convertType in that
  /// it is used to convert to the memory representation for a type. For
  /// example, the scalar representation for bool is i1, but the memory
  /// representation is usually i8 or i32, depending on the target.
  // TODO: convert this comment to account for MLIR's equivalence
  mlir::Type convertTypeForMem(tsuki::QualType, bool forBitField = false);

  /// Get the CIR function type for \arg Info.
  cir::FuncType getFunctionType(const CIRGenFunctionInfo &info);

  cir::FuncType getFunctionType(tsuki::GlobalDecl gd);

  /// Determine if a C++ inheriting constructor should have parameters matching
  /// those of its inherited constructor.
  bool inheritingCtorHasParams(const InheritedConstructor &inherited,
                               CXXCtorType type);

  // The arrangement methods are split into three families:
  //   - those meant to drive the signature and prologue/epilogue
  //     of a function declaration or definition,
  //   - those meant for the computation of the CIR type for an abstract
  //     appearance of a function, and
  //   - those meant for performing the CIR-generation of a call.
  // They differ mainly in how they deal with optional (i.e. variadic)
  // arguments, as well as unprototyped functions.
  //
  // Key points:
  // - The CIRGenFunctionInfo for emitting a specific call site must include
  //   entries for the optional arguments.
  // - The function type used at the call site must reflect the formal
  // signature
  //   of the declaration being called, or else the call will go away.
  // - For the most part, unprototyped functions are called by casting to a
  //   formal signature inferred from the specific argument types used at the
  //   call-site. However, some targets (e.g. x86-64) screw with this for
  //   compatability reasons.

  const CIRGenFunctionInfo &arrangeGlobalDeclaration(GlobalDecl gd);

  /// UpdateCompletedType - when we find the full definition for a TagDecl,
  /// replace the 'opaque' type we previously made for it if applicable.
  void updateCompletedType(const tsuki::TagDecl *td);

  /// Free functions are functions that are compatible with an ordinary C
  /// function pointer type.
  const CIRGenFunctionInfo &
  arrangeFunctionDeclaration(const tsuki::FunctionDecl *fd);

  /// A builtin function is a freestanding function using the default
  /// C conventions.
  const CIRGenFunctionInfo &arrangeBuiltinFunctionCall(QualType resultType,
                                                       const CallArgList &args);

  /// Return whether a type can be zero-initialized (in the C++ sense) with an
  /// LLVM zeroinitializer.
  bool isZeroInitializable(tsuki::QualType ty);
  bool isZeroInitializable(const RecordDecl *rd);

  const CIRGenFunctionInfo &arrangeCXXConstructorCall(
      const CallArgList &args, const tsuki::CXXConstructorDecl *d,
      tsuki::CXXCtorType ctorKind, unsigned extraPrefixArgs,
      unsigned extraSuffixArgs, bool passProtoArgs = true);

  const CIRGenFunctionInfo &
  arrangeCXXMethodCall(const CallArgList &args,
                       const tsuki::FunctionProtoType *type,
                       RequiredArgs required, unsigned numPrefixArgs);

  /// C++ methods have some special rules and also have implicit parameters.
  const CIRGenFunctionInfo &
  arrangeCXXMethodDeclaration(const tsuki::CXXMethodDecl *md);
  const CIRGenFunctionInfo &arrangeCXXStructorDeclaration(tsuki::GlobalDecl gd);

  const CIRGenFunctionInfo &
  arrangeCXXMethodType(const tsuki::CXXRecordDecl *rd,
                       const tsuki::FunctionProtoType *ftp,
                       const tsuki::CXXMethodDecl *md);

  const CIRGenFunctionInfo &arrangeFreeFunctionCall(const CallArgList &args,
                                                    const FunctionType *fnType);

  const CIRGenFunctionInfo &
  arrangeCIRFunctionInfo(CanQualType returnType, bool isInstanceMethod,
                         llvm::ArrayRef<CanQualType> argTypes,
                         FunctionType::ExtInfo info, RequiredArgs required);

  const CIRGenFunctionInfo &
  arrangeFreeFunctionType(CanQual<FunctionProtoType> fpt);
  const CIRGenFunctionInfo &
  arrangeFreeFunctionType(CanQual<FunctionNoProtoType> fnpt);

  unsigned getTargetAddressSpace(QualType ty) const;
};

} // namespace tsuki::CIRGen

#endif
