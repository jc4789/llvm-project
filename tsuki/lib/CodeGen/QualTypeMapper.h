//==---- QualTypeMapper.h - Maps Tsuki QualType to LLVMABI Types -----------==//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Maps Tsuki QualType instances to corresponding LLVM ABI type
/// representations. This mapper translates high-level type information from the
/// AST into low-level ABI-specific types that encode size, alignment, and
/// layout details required for code generation and cross-language
/// interoperability.
///
//===----------------------------------------------------------------------===//
#ifndef TSUKI_LIB_CODEGEN_QUALTYPE_MAPPER_H
#define TSUKI_LIB_CODEGEN_QUALTYPE_MAPPER_H

#include "tsuki/AST/ASTContext.h"
#include "tsuki/AST/Decl.h"
#include "tsuki/AST/Type.h"
#include "tsuki/AST/TypeOrdering.h"
#include "llvm/ABI/Types.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/IR/DataLayout.h"
#include "llvm/Support/Allocator.h"

namespace tsuki {
namespace CodeGen {

class QualTypeMapper {
private:
  tsuki::ASTContext &ASTCtx;
  const llvm::DataLayout &DL;
  llvm::abi::TypeBuilder Builder;

  llvm::DenseMap<QualType, const llvm::abi::Type *> TypeCache;

  const llvm::abi::Type *convertTypeImpl(QualType QT);
  const llvm::abi::Type *convertBuiltinType(const tsuki::BuiltinType *BT);
  const llvm::abi::Type *convertArrayType(const tsuki::ArrayType *AT);
  const llvm::abi::Type *convertVectorType(const tsuki::VectorType *VT);
  const llvm::abi::Type *convertRecordType(const tsuki::RecordType *RT);
  const llvm::abi::Type *convertEnumType(const tsuki::EnumType *ET);
  const llvm::abi::Type *convertComplexType(const ComplexType *CT);
  const llvm::abi::Type *
  convertMemberPointerType(const tsuki::MemberPointerType *MPT);
  const llvm::abi::Type *convertMatrixType(const ConstantMatrixType *MT);

  const llvm::abi::RecordType *convertStructType(const tsuki::RecordDecl *RD);
  const llvm::abi::RecordType *convertUnionType(const tsuki::RecordDecl *RD);
  const llvm::abi::Type *createPointerTypeForPointee(QualType PointeeType);
  const llvm::abi::RecordType *convertCXXRecordType(const CXXRecordDecl *RD);

  void computeFieldInfo(const tsuki::RecordDecl *RD,
                        SmallVectorImpl<llvm::abi::FieldInfo> &Fields,
                        const tsuki::ASTRecordLayout &Layout);

  llvm::TypeSize getTypeSize(tsuki::QualType QT) const;
  llvm::Align getTypeAlign(tsuki::QualType QT) const;
  uint64_t getPointerSize() const;
  uint64_t getPointerAlign() const;

public:
  explicit QualTypeMapper(tsuki::ASTContext &Ctx, const llvm::DataLayout &DL,
                          llvm::BumpPtrAllocator &Alloc)
      : ASTCtx(Ctx), DL(DL), Builder(Alloc) {}

  const llvm::abi::Type *convertType(tsuki::QualType QT);

  void clearCache() { TypeCache.clear(); }

  llvm::abi::TypeBuilder &getTypeBuilder() { return Builder; }
};

} // namespace CodeGen
} // namespace tsuki

#endif // TSUKI_LIB_CODEGEN_QUALTYPE_MAPPER_H
