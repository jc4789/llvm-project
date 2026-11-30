//===------- NocturneCXXABI.cpp - AST support for Nocturne C++ ABI --------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This provides native C++ AST support targeting the Nocturne OS C++ ABI
// (docs/nocturne-cxx-abi.md).
//
//===----------------------------------------------------------------------===//

#include "CXXABI.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/Mangle.h"
#include "clang/AST/MangleNumberingContext.h"
#include "clang/AST/RecordLayout.h"
#include "clang/AST/Type.h"
#include "clang/Basic/Specifiers.h"
#include "clang/Basic/TargetInfo.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/Hashing.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/iterator.h"
#include "llvm/Support/raw_ostream.h"

using namespace clang;

namespace {

static const IdentifierInfo *findAnonymousUnionMemberName(const VarDecl &VD) {
  const auto *RD = VD.getType()->castAsRecordDecl();
  assert(RD->isUnion() && "RecordType is expected to be a union.");
  if (const FieldDecl *FD = RD->findFirstNamedDataMember())
    return FD->getIdentifier();
  return nullptr;
}

/// Key representing the sequence of binding identifiers in a structured
/// binding (DecompositionDecl) for deterministic numbering.
struct NocturneDecompositionDeclName {
  using BindingArray = ArrayRef<const BindingDecl *>;
  BindingArray Bindings;

  struct Iterator
      : llvm::iterator_adaptor_base<Iterator, BindingArray::const_iterator,
                                    std::random_access_iterator_tag,
                                    const IdentifierInfo *> {
    Iterator(BindingArray::const_iterator It) : iterator_adaptor_base(It) {}
    const IdentifierInfo *operator*() const {
      return (*this->I)->getIdentifier();
    }
  };

  Iterator begin() const { return Iterator(Bindings.begin()); }
  Iterator end() const { return Iterator(Bindings.end()); }
};

} // end anonymous namespace

namespace llvm {
template <> struct DenseMapInfo<NocturneDecompositionDeclName> {
  static unsigned getHashValue(NocturneDecompositionDeclName Key) {
    return llvm::hash_combine_range(Key);
  }
  static bool isEqual(NocturneDecompositionDeclName LHS,
                      NocturneDecompositionDeclName RHS) {
    return LHS.Bindings.size() == RHS.Bindings.size() &&
           std::equal(LHS.begin(), LHS.end(), RHS.begin());
  }
};
} // namespace llvm

namespace {

/// Native Nocturne mangling numbering context for lambdas, blocks,
/// static locals, and unnamed/local tag declarations.
class NocturneMangleNumberingContext : public MangleNumberingContext {
  NocturneMangleContext *Mangler;
  llvm::StringMap<unsigned> LambdaManglingNumbers;
  unsigned BlockManglingNumber = 0;
  unsigned StaticLocalNumber = 0;
  llvm::DenseMap<const IdentifierInfo *, unsigned> VarManglingNumbers;
  llvm::DenseMap<const IdentifierInfo *, unsigned> TagManglingNumbers;
  llvm::DenseMap<NocturneDecompositionDeclName, unsigned>
      DecompositionManglingNumbers;

public:
  explicit NocturneMangleNumberingContext(NocturneMangleContext *Mangler)
      : Mangler(Mangler) {}

  unsigned getManglingNumber(const CXXMethodDecl *CallOperator) override {
    const CXXRecordDecl *Lambda = CallOperator->getParent();
    assert(Lambda->isLambda());

    llvm::SmallString<128> LambdaSig;
    llvm::raw_svector_ostream Out(LambdaSig);
    Mangler->mangleLambdaSig(Lambda, Out);
    return ++LambdaManglingNumbers[LambdaSig];
  }

  unsigned getManglingNumber(const BlockDecl *BD) override {
    return ++BlockManglingNumber;
  }

  unsigned getStaticLocalNumber(const VarDecl *VD) override {
    return ++StaticLocalNumber;
  }

  unsigned getManglingNumber(const VarDecl *VD, unsigned) override {
    if (const auto *DD = dyn_cast<DecompositionDecl>(VD)) {
      NocturneDecompositionDeclName Name{DD->bindings()};
      return ++DecompositionManglingNumbers[Name];
    }

    const IdentifierInfo *Identifier = VD->getIdentifier();
    if (!Identifier)
      Identifier = findAnonymousUnionMemberName(*VD);
    return ++VarManglingNumbers[Identifier];
  }

  unsigned getManglingNumber(const TagDecl *TD, unsigned) override {
    return ++TagManglingNumbers[TD->getIdentifier()];
  }
};

/// Native Nocturne C++ ABI AST implementation (docs/nocturne-cxx-abi.md).
class NocturneCXXABI final : public CXXABI {
  ASTContext &Context;
  std::unique_ptr<NocturneMangleContext> Mangler;
  llvm::SmallDenseMap<CXXRecordDecl *, CXXConstructorDecl *> RecordToCopyCtor;
  llvm::SmallDenseMap<const TagDecl *, TypedefNameDecl *>
      UnnamedTagDeclToTypedefNameDecl;
  llvm::SmallDenseMap<const TagDecl *, DeclaratorDecl *>
      UnnamedTagDeclToDeclaratorDecl;

public:
  explicit NocturneCXXABI(ASTContext &Ctx)
      : Context(Ctx),
        Mangler(NocturneMangleContext::create(Ctx, Ctx.getDiagnostics())) {}

  /// Nocturne member pointer layout (docs/nocturne-cxx-abi.md §2):
  /// - Data member pointer: 8 bytes (int64_t offset, INT64_MIN null), align 8.
  /// - Member function pointer: 24 bytes (3 x uint64_t: {target, this_adjust,
  ///   kind}), align 8, zero bit-stealing, zero padding.
  MemberPointerInfo
  getMemberPointerInfo(const MemberPointerType *MPT) const override {
    if (MPT->isMemberFunctionPointer())
      return {192, 64, false};
    return {64, 64, false};
  }

  /// All Nocturne C++ methods use the native Nocturne calling convention
  /// (docs/nocturne-native-abi.md §0), represented as CC_C.
  CallingConv getDefaultMethodCallConv(bool isVariadic) const override {
    return CC_C;
  }

  /// A class is nearly empty if it is dynamic and its non-virtual layout
  /// consists solely of a single vptr (no non-empty data fields or non-empty
  /// non-virtual bases).
  bool isNearlyEmpty(const CXXRecordDecl *RD) const override {
    if (!RD->isDynamicClass())
      return false;

    const ASTRecordLayout &Layout = Context.getASTRecordLayout(RD);
    CharUnits PointerSize = Context.toCharUnitsFromBits(
        Context.getTargetInfo().getPointerWidth(LangAS::Default));
    if (Layout.getNonVirtualSize() != PointerSize)
      return false;

    if (!RD->field_empty())
      return false;

    for (const CXXBaseSpecifier &Base : RD->bases()) {
      if (Base.isVirtual())
        continue;
      const CXXRecordDecl *BaseRD = Base.getType()->getAsCXXRecordDecl();
      if (!BaseRD)
        continue;
      if (BaseRD->isDynamicClass()) {
        if (!isNearlyEmpty(BaseRD))
          return false;
      } else if (!BaseRD->isEmpty()) {
        return false;
      }
    }
    return true;
  }

  std::unique_ptr<MangleNumberingContext>
  createMangleNumberingContext() const override {
    return std::make_unique<NocturneMangleNumberingContext>(Mangler.get());
  }

  void addCopyConstructorForExceptionObject(CXXRecordDecl *RD,
                                            CXXConstructorDecl *CD) override {
    assert(CD != nullptr);
    assert(RecordToCopyCtor[RD] == nullptr || RecordToCopyCtor[RD] == CD);
    RecordToCopyCtor[RD] = CD;
  }

  const CXXConstructorDecl *
  getCopyConstructorForExceptionObject(CXXRecordDecl *RD) override {
    return RecordToCopyCtor.lookup(RD);
  }

  void addTypedefNameForUnnamedTagDecl(TagDecl *TD,
                                       TypedefNameDecl *DD) override {
    TD = TD->getCanonicalDecl();
    UnnamedTagDeclToTypedefNameDecl.try_emplace(TD, DD);
  }

  TypedefNameDecl *
  getTypedefNameForUnnamedTagDecl(const TagDecl *TD) override {
    return UnnamedTagDeclToTypedefNameDecl.lookup(TD->getCanonicalDecl());
  }

  void addDeclaratorForUnnamedTagDecl(TagDecl *TD,
                                      DeclaratorDecl *DD) override {
    TD = TD->getCanonicalDecl();
    UnnamedTagDeclToDeclaratorDecl.try_emplace(TD, DD);
  }

  DeclaratorDecl *getDeclaratorForUnnamedTagDecl(const TagDecl *TD) override {
    return UnnamedTagDeclToDeclaratorDecl.lookup(TD->getCanonicalDecl());
  }
};

} // end anonymous namespace

CXXABI *clang::CreateNocturneCXXABI(ASTContext &Ctx) {
  return new NocturneCXXABI(Ctx);
}
