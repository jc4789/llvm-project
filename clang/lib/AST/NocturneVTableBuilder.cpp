//===--- NocturneVTableBuilder.cpp - Nocturne OS Native VTable Builder ----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Implements the 100% native Nocturne C++ ABI vtable layout builder and
// NocturneVTableContext specified in docs/nocturne-cxx-abi.md §3.
//
// Every vtable entry is a 64-bit (8-byte) slot:
//   V - 16 - 8k (k >= 1): vbase / vcall offsets (if any)
//   V - 16              : offset_to_top
//   V - 8               : RTTI self-relative offset (0 when RTTI disabled)
//   V + 8i (i >= 0)     : virtual function self-relative offsets
//
//===----------------------------------------------------------------------===//

#include "clang/AST/VTableBuilder.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/CXXInheritance.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/Expr.h"
#include "clang/AST/RecordLayout.h"
#include "clang/Basic/TargetInfo.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SetVector.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/raw_ostream.h"
#include <algorithm>
#include <cinttypes>
#include <map>
#include <set>
#include <string>
#include <tuple>

using namespace clang;

namespace {

/// Nocturne vtable slot width is always 64 bits (8 bytes) per
/// docs/nocturne-cxx-abi.md §3.
static CharUnits getNocturneVTableSlotSize() {
  return CharUnits::fromQuantity(8);
}

static int64_t getVCallOffsetSlot(const ThisAdjustment &Adj) {
  return Adj.Virtual.Itanium.VCallOffsetOffset;
}

static void setVCallOffsetSlot(ThisAdjustment &Adj, int64_t Offset) {
  Adj.Virtual.Itanium.VCallOffsetOffset = Offset;
}

static int64_t getVBaseOffsetSlot(const ReturnAdjustment &Adj) {
  return Adj.Virtual.Itanium.VBaseOffsetOffset;
}

static void setVBaseOffsetSlot(ReturnAdjustment &Adj, int64_t Offset) {
  Adj.Virtual.Itanium.VBaseOffsetOffset = Offset;
}

/// Represents an offset from a derived class to a direct or indirect base.
struct NocturneBaseOffset {
  const CXXRecordDecl *DerivedClass = nullptr;
  const CXXRecordDecl *VirtualBase = nullptr;
  CharUnits NonVirtualOffset = CharUnits::Zero();

  NocturneBaseOffset() = default;
  NocturneBaseOffset(const CXXRecordDecl *DerivedClass,
                     const CXXRecordDecl *VirtualBase,
                     CharUnits NonVirtualOffset)
      : DerivedClass(DerivedClass), VirtualBase(VirtualBase),
        NonVirtualOffset(NonVirtualOffset) {}

  bool isEmpty() const { return NonVirtualOffset.isZero() && !VirtualBase; }
};

static NocturneBaseOffset computeBaseOffset(const ASTContext &Context,
                                            const CXXRecordDecl *DerivedRD,
                                            const CXXBasePath &Path) {
  CharUnits NonVirtualOffset = CharUnits::Zero();
  unsigned NonVirtualStart = 0;
  const CXXRecordDecl *VirtualBase = nullptr;

  for (unsigned I = Path.size(); I != 0; --I) {
    const CXXBasePathElement &Elem = Path[I - 1];
    if (Elem.Base->isVirtual()) {
      NonVirtualStart = I;
      VirtualBase = Elem.Base->getType()->getAsCXXRecordDecl();
      break;
    }
  }

  for (unsigned I = NonVirtualStart, E = Path.size(); I != E; ++I) {
    const CXXBasePathElement &Elem = Path[I];
    const ASTRecordLayout &Layout = Context.getASTRecordLayout(Elem.Class);
    const CXXRecordDecl *Base = Elem.Base->getType()->getAsCXXRecordDecl();
    NonVirtualOffset += Layout.getBaseClassOffset(Base);
  }

  return NocturneBaseOffset(DerivedRD, VirtualBase, NonVirtualOffset);
}

static NocturneBaseOffset computeBaseOffset(const ASTContext &Context,
                                            const CXXRecordDecl *BaseRD,
                                            const CXXRecordDecl *DerivedRD) {
  CXXBasePaths Paths(/*FindAmbiguities=*/false, /*RecordPaths=*/true,
                     /*DetectVirtual=*/false);
  if (!DerivedRD->isDerivedFrom(BaseRD, Paths))
    llvm_unreachable("Class must be derived from base class");
  return computeBaseOffset(Context, DerivedRD, Paths.front());
}

static NocturneBaseOffset
computeReturnAdjustmentBaseOffset(ASTContext &Context,
                                  const CXXMethodDecl *DerivedMD,
                                  const CXXMethodDecl *BaseMD) {
  const auto *BaseFT = BaseMD->getType()->castAs<FunctionType>();
  const auto *DerivedFT = DerivedMD->getType()->castAs<FunctionType>();

  CanQualType CanDerivedRet =
      Context.getCanonicalType(DerivedFT->getReturnType());
  CanQualType CanBaseRet = Context.getCanonicalType(BaseFT->getReturnType());

  assert(CanDerivedRet->getTypeClass() == CanBaseRet->getTypeClass() &&
         "Covariant return types must share the same type class");

  if (CanDerivedRet == CanBaseRet)
    return NocturneBaseOffset();

  if (isa<ReferenceType>(CanDerivedRet)) {
    CanDerivedRet = CanDerivedRet->getAs<ReferenceType>()->getPointeeType();
    CanBaseRet = CanBaseRet->getAs<ReferenceType>()->getPointeeType();
  } else if (isa<PointerType>(CanDerivedRet)) {
    CanDerivedRet = CanDerivedRet->getAs<PointerType>()->getPointeeType();
    CanBaseRet = CanBaseRet->getAs<PointerType>()->getPointeeType();
  } else {
    llvm_unreachable("Unexpected covariant return type");
  }

  if (CanDerivedRet.getUnqualifiedType() == CanBaseRet.getUnqualifiedType())
    return NocturneBaseOffset();

  const auto *DerivedRD =
      cast<CXXRecordDecl>(cast<RecordType>(CanDerivedRet)->getDecl())
          ->getDefinitionOrSelf();
  const auto *BaseRD =
      cast<CXXRecordDecl>(cast<RecordType>(CanBaseRet)->getDecl());
  return computeBaseOffset(Context, BaseRD, DerivedRD);
}

/// Tracks the final overriders for every virtual method in all base subobjects
/// of MostDerivedClass (in LayoutClass layout coordinates).
class NocturneFinalOverriders {
public:
  struct OverriderInfo {
    const CXXMethodDecl *Method = nullptr;
    const CXXRecordDecl *VirtualBase = nullptr;
    CharUnits Offset = CharUnits::Zero();
  };

private:
  const CXXRecordDecl *MostDerivedClass;
  const CharUnits MostDerivedClassOffset;
  const CXXRecordDecl *LayoutClass;
  ASTContext &Context;
  const ASTRecordLayout &MostDerivedClassLayout;

  using MethodBaseOffsetPairTy = std::pair<const CXXMethodDecl *, CharUnits>;
  llvm::DenseMap<MethodBaseOffsetPairTy, OverriderInfo> OverridersMap;

  using SubobjectKeyTy = std::pair<const CXXRecordDecl *, unsigned>;
  using SubobjectOffsetMapTy = llvm::DenseMap<SubobjectKeyTy, CharUnits>;
  using SubobjectCountMapTy = llvm::DenseMap<const CXXRecordDecl *, unsigned>;

  void computeBaseOffsets(BaseSubobject Base, bool IsVirtual,
                          CharUnits OffsetInLayoutClass,
                          SubobjectOffsetMapTy &SubobjectOffsets,
                          SubobjectOffsetMapTy &SubobjectLayoutClassOffsets,
                          SubobjectCountMapTy &SubobjectCounts) {
    const CXXRecordDecl *RD = Base.getBase();
    unsigned SubobjectNumber = IsVirtual ? 0 : ++SubobjectCounts[RD];

    SubobjectKeyTy Key(RD, SubobjectNumber);
    assert(!SubobjectOffsets.count(Key) && "Duplicate subobject offset");
    SubobjectOffsets[Key] = Base.getBaseOffset();
    SubobjectLayoutClassOffsets[Key] = OffsetInLayoutClass;

    for (const CXXBaseSpecifier &B : RD->bases()) {
      const CXXRecordDecl *BaseDecl = B.getType()->getAsCXXRecordDecl();
      CharUnits BaseOffset;
      CharUnits BaseOffsetInLayoutClass;

      if (B.isVirtual()) {
        if (SubobjectOffsets.count(SubobjectKeyTy(BaseDecl, 0)))
          continue;

        const ASTRecordLayout &LayoutClassLayout =
            Context.getASTRecordLayout(LayoutClass);
        BaseOffset = MostDerivedClassLayout.getVBaseClassOffset(BaseDecl);
        BaseOffsetInLayoutClass =
            LayoutClassLayout.getVBaseClassOffset(BaseDecl);
      } else {
        const ASTRecordLayout &Layout = Context.getASTRecordLayout(RD);
        CharUnits RelOffset = Layout.getBaseClassOffset(BaseDecl);
        BaseOffset = Base.getBaseOffset() + RelOffset;
        BaseOffsetInLayoutClass = OffsetInLayoutClass + RelOffset;
      }

      computeBaseOffsets(BaseSubobject(BaseDecl, BaseOffset), B.isVirtual(),
                         BaseOffsetInLayoutClass, SubobjectOffsets,
                         SubobjectLayoutClassOffsets, SubobjectCounts);
    }
  }

public:
  NocturneFinalOverriders(const CXXRecordDecl *MostDerivedClass,
                          CharUnits MostDerivedClassOffset,
                          const CXXRecordDecl *LayoutClass)
      : MostDerivedClass(MostDerivedClass),
        MostDerivedClassOffset(MostDerivedClassOffset),
        LayoutClass(LayoutClass), Context(MostDerivedClass->getASTContext()),
        MostDerivedClassLayout(Context.getASTRecordLayout(MostDerivedClass)) {
    SubobjectOffsetMapTy SubobjectOffsets;
    SubobjectOffsetMapTy SubobjectLayoutClassOffsets;
    SubobjectCountMapTy SubobjectCounts;

    computeBaseOffsets(BaseSubobject(MostDerivedClass, CharUnits::Zero()),
                       /*IsVirtual=*/false, MostDerivedClassOffset,
                       SubobjectOffsets, SubobjectLayoutClassOffsets,
                       SubobjectCounts);

    CXXFinalOverriderMap FinalOverriders;
    MostDerivedClass->getFinalOverriders(FinalOverriders);

    for (const auto &Entry : FinalOverriders) {
      const CXXMethodDecl *MD = Entry.first;
      const OverridingMethods &Methods = Entry.second;

      for (const auto &M : Methods) {
        unsigned SubobjectNumber = M.first;
        SubobjectKeyTy BaseKey(MD->getParent(), SubobjectNumber);
        assert(SubobjectOffsets.count(BaseKey) && "Missing subobject offset");
        CharUnits BaseOffset = SubobjectOffsets[BaseKey];

        assert(M.second.size() == 1 && "Final overrider is not unique");
        const UniqueVirtualMethod &UVM = M.second.front();

        const CXXRecordDecl *OverriderRD = UVM.Method->getParent();
        SubobjectKeyTy OverriderKey(OverriderRD, UVM.Subobject);
        assert(SubobjectLayoutClassOffsets.count(OverriderKey) &&
               "Missing overrider subobject offset");
        CharUnits OverriderOffset = SubobjectLayoutClassOffsets[OverriderKey];

        OverriderInfo &Info = OverridersMap[{MD, BaseOffset}];
        assert(!Info.Method && "Duplicate final overrider entry");
        Info.Method = UVM.Method;
        Info.VirtualBase = UVM.InVirtualSubobject;
        Info.Offset = OverriderOffset;
      }
    }
  }

  OverriderInfo getOverrider(const CXXMethodDecl *MD,
                             CharUnits BaseOffset) const {
    auto It = OverridersMap.find({MD, BaseOffset});
    assert(It != OverridersMap.end() && "Missing final overrider");
    return It->second;
  }
};

static bool hasSameVirtualSignature(const CXXMethodDecl *LHS,
                                    const CXXMethodDecl *RHS) {
  const auto *LT =
      cast<FunctionProtoType>(LHS->getType().getCanonicalType());
  const auto *RT =
      cast<FunctionProtoType>(RHS->getType().getCanonicalType());
  if (LT == RT)
    return true;
  if (LT->getMethodQuals() != RT->getMethodQuals())
    return false;
  return LT->getParamTypes() == RT->getParamTypes();
}

/// Maps virtual methods to their vcall offset slot relative to the address
/// point in a virtual base vtable.
class NocturneVCallOffsetMap {
  SmallVector<std::pair<const CXXMethodDecl *, CharUnits>, 16> Offsets;

  static bool methodsCanShareVCallOffset(const CXXMethodDecl *LHS,
                                         const CXXMethodDecl *RHS) {
    assert(VTableContextBase::hasVtableSlot(LHS) && "LHS must be virtual");
    assert(VTableContextBase::hasVtableSlot(RHS) && "RHS must be virtual");
    if (isa<CXXDestructorDecl>(LHS))
      return isa<CXXDestructorDecl>(RHS);
    if (LHS->getDeclName() != RHS->getDeclName())
      return false;
    return hasSameVirtualSignature(LHS, RHS);
  }

public:
  bool addVCallOffset(const CXXMethodDecl *MD, CharUnits OffsetOffset) {
    for (const auto &Pair : Offsets)
      if (methodsCanShareVCallOffset(Pair.first, MD))
        return false;
    Offsets.push_back({MD, OffsetOffset});
    return true;
  }

  CharUnits getVCallOffsetOffset(const CXXMethodDecl *MD) const {
    for (const auto &Pair : Offsets)
      if (methodsCanShareVCallOffset(Pair.first, MD))
        return Pair.second;
    llvm_unreachable("Missing vcall offset slot");
  }

  bool empty() const { return Offsets.empty(); }
};

/// Builds the 64-bit vcall and vbase offset slots located above offset_to_top
/// and RTTI (`V - 16 - 8k`, k >= 1) in a Nocturne vtable.
class NocturneVCallAndVBaseOffsetBuilder {
public:
  using VBaseOffsetOffsetsMapTy =
      llvm::DenseMap<const CXXRecordDecl *, CharUnits>;

private:
  const CXXRecordDecl *MostDerivedClass;
  const CXXRecordDecl *LayoutClass;
  ASTContext &Context;
  SmallVector<VTableComponent, 64> Components;
  llvm::SmallPtrSet<const CXXRecordDecl *, 4> VisitedVirtualBases;
  NocturneVCallOffsetMap VCallOffsets;
  VBaseOffsetOffsetsMapTy VBaseOffsetOffsets;
  const NocturneFinalOverriders *Overriders;

  /// Computes the byte offset relative to the vtable address point V for the
  /// next vbase/vcall slot. Per docs/nocturne-cxx-abi.md §3:
  ///   V - 8           : RTTI (always present; 0 when RTTI is disabled)
  ///   V - 16          : offset_to_top
  ///   V - 16 - 8k     : vbase / vcall offsets (k = Components.size() + 1)
  CharUnits getCurrentOffsetOffset() const {
    int64_t OffsetIndex = -(static_cast<int64_t>(3 + Components.size()));
    return getNocturneVTableSlotSize() * OffsetIndex;
  }

  void addVCallOffsets(BaseSubobject Base, CharUnits VBaseOffset) {
    const CXXRecordDecl *RD = Base.getBase();
    const ASTRecordLayout &Layout = Context.getASTRecordLayout(RD);
    const CXXRecordDecl *PrimaryBase = Layout.getPrimaryBase();

    if (PrimaryBase && !Layout.isPrimaryBaseVirtual()) {
      assert(Layout.getBaseClassOffset(PrimaryBase).isZero() &&
             "Primary base must be at offset 0");
      addVCallOffsets(BaseSubobject(PrimaryBase, Base.getBaseOffset()),
                      VBaseOffset);
    }

    for (const CXXMethodDecl *MD : RD->methods()) {
      if (!VTableContextBase::hasVtableSlot(MD))
        continue;
      MD = MD->getCanonicalDecl();

      CharUnits OffsetOffset = getCurrentOffsetOffset();
      if (!VCallOffsets.addVCallOffset(MD, OffsetOffset))
        continue;

      CharUnits Offset = CharUnits::Zero();
      if (Overriders) {
        NocturneFinalOverriders::OverriderInfo Overrider =
            Overriders->getOverrider(MD, Base.getBaseOffset());
        Offset = Overrider.Offset - VBaseOffset;
      }
      Components.push_back(VTableComponent::MakeVCallOffset(Offset));
    }

    for (const CXXBaseSpecifier &B : RD->bases()) {
      if (B.isVirtual())
        continue;
      const CXXRecordDecl *BaseDecl = B.getType()->getAsCXXRecordDecl();
      if (BaseDecl == PrimaryBase)
        continue;
      CharUnits BaseOffset =
          Base.getBaseOffset() + Layout.getBaseClassOffset(BaseDecl);
      addVCallOffsets(BaseSubobject(BaseDecl, BaseOffset), VBaseOffset);
    }
  }

  void addVBaseOffsets(const CXXRecordDecl *RD, CharUnits OffsetInLayoutClass) {
    const ASTRecordLayout &LayoutClassLayout =
        Context.getASTRecordLayout(LayoutClass);

    for (const CXXBaseSpecifier &B : RD->bases()) {
      const CXXRecordDecl *BaseDecl = B.getType()->getAsCXXRecordDecl();
      if (B.isVirtual() && VisitedVirtualBases.insert(BaseDecl).second) {
        CharUnits Offset =
            LayoutClassLayout.getVBaseClassOffset(BaseDecl) -
            OffsetInLayoutClass;
        assert(!VBaseOffsetOffsets.count(BaseDecl) &&
               "Duplicate vbase offset offset");
        CharUnits VBaseOffsetOffset = getCurrentOffsetOffset();
        VBaseOffsetOffsets.insert({BaseDecl, VBaseOffsetOffset});
        Components.push_back(VTableComponent::MakeVBaseOffset(Offset));
      }
      addVBaseOffsets(BaseDecl, OffsetInLayoutClass);
    }
  }

  void addVCallAndVBaseOffsets(BaseSubobject Base, bool BaseIsVirtual,
                               CharUnits RealBaseOffset) {
    const ASTRecordLayout &Layout = Context.getASTRecordLayout(Base.getBase());

    if (const CXXRecordDecl *PrimaryBase = Layout.getPrimaryBase()) {
      bool PrimaryBaseIsVirtual = Layout.isPrimaryBaseVirtual();
      CharUnits PrimaryBaseOffset;

      if (PrimaryBaseIsVirtual) {
        assert(Layout.getVBaseClassOffset(PrimaryBase).isZero() &&
               "Primary virtual base must be at offset 0");
        const ASTRecordLayout &MostDerivedLayout =
            Context.getASTRecordLayout(MostDerivedClass);
        PrimaryBaseOffset = MostDerivedLayout.getVBaseClassOffset(PrimaryBase);
      } else {
        assert(Layout.getBaseClassOffset(PrimaryBase).isZero() &&
               "Primary base must be at offset 0");
        PrimaryBaseOffset = Base.getBaseOffset();
      }

      addVCallAndVBaseOffsets(BaseSubobject(PrimaryBase, PrimaryBaseOffset),
                              PrimaryBaseIsVirtual, RealBaseOffset);
    }

    addVBaseOffsets(Base.getBase(), RealBaseOffset);
    if (BaseIsVirtual)
      addVCallOffsets(Base, RealBaseOffset);
  }

public:
  NocturneVCallAndVBaseOffsetBuilder(const CXXRecordDecl *MostDerivedClass,
                                     const CXXRecordDecl *LayoutClass,
                                     const NocturneFinalOverriders *Overriders,
                                     BaseSubobject Base, bool BaseIsVirtual,
                                     CharUnits OffsetInLayoutClass)
      : MostDerivedClass(MostDerivedClass), LayoutClass(LayoutClass),
        Context(MostDerivedClass->getASTContext()), Overriders(Overriders) {
    addVCallAndVBaseOffsets(Base, BaseIsVirtual, OffsetInLayoutClass);
  }

  using const_iterator =
      SmallVector<VTableComponent, 64>::const_reverse_iterator;
  const_iterator components_begin() const { return Components.rbegin(); }
  const_iterator components_end() const { return Components.rend(); }

  const NocturneVCallOffsetMap &getVCallOffsets() const { return VCallOffsets; }
  const VBaseOffsetOffsetsMapTy &getVBaseOffsetOffsets() const {
    return VBaseOffsetOffsets;
  }
};

using OverriddenMethodsSetTy = llvm::SmallPtrSet<const CXXMethodDecl *, 8>;
using PrimaryBasesSetVectorTy = llvm::SmallSetVector<const CXXRecordDecl *, 8>;

template <typename VisitorTy>
static void visitAllOverriddenMethods(const CXXMethodDecl *MD,
                                      VisitorTy &Visitor) {
  assert(VTableContextBase::hasVtableSlot(MD) && "Method must be virtual");
  for (const CXXMethodDecl *OverriddenMD : MD->overridden_methods()) {
    if (!Visitor(OverriddenMD))
      continue;
    visitAllOverriddenMethods(OverriddenMD, Visitor);
  }
}

static void computeAllOverriddenMethods(const CXXMethodDecl *MD,
                                        OverriddenMethodsSetTy &Out) {
  auto Collector = [&](const CXXMethodDecl *OverriddenMD) {
    return Out.insert(OverriddenMD).second;
  };
  visitAllOverriddenMethods(MD, Collector);
}

static bool overridesIndirectMethodInBases(const CXXMethodDecl *MD,
                                           PrimaryBasesSetVectorTy &Bases) {
  if (Bases.count(MD->getParent()))
    return true;
  for (const CXXMethodDecl *OverriddenMD : MD->overridden_methods())
    if (overridesIndirectMethodInBases(OverriddenMD, Bases))
      return true;
  return false;
}

static const CXXMethodDecl *
findNearestOverriddenMethod(const CXXMethodDecl *MD,
                            PrimaryBasesSetVectorTy &Bases) {
  OverriddenMethodsSetTy OverriddenMethods;
  computeAllOverriddenMethods(MD, OverriddenMethods);

  for (const CXXRecordDecl *PrimaryBase : llvm::reverse(Bases)) {
    for (const CXXMethodDecl *OverriddenMD : OverriddenMethods)
      if (OverriddenMD->getParent() == PrimaryBase)
        return OverriddenMD;
  }
  return nullptr;
}

/// Standalone Nocturne vtable builder computing 64-bit primary, secondary,
/// virtual base, and construction vtable layouts.
class NocturneVTableBuilder {
public:
  using VBaseOffsetOffsetsMapTy =
      llvm::DenseMap<const CXXRecordDecl *, CharUnits>;
  using AddressPointsMapTy = VTableLayout::AddressPointsMapTy;
  using MethodVTableIndicesTy = llvm::DenseMap<GlobalDecl, int64_t>;
  using VTableThunksMapTy = llvm::DenseMap<uint64_t, ThunkInfo>;
  using ThunkInfoVectorTy = SmallVector<ThunkInfo, 1>;
  using ThunksMapTy = llvm::DenseMap<const CXXMethodDecl *, ThunkInfoVectorTy>;

private:
  NocturneVTableContext &VTables;
  const CXXRecordDecl *MostDerivedClass;
  const CharUnits MostDerivedClassOffset;
  bool MostDerivedClassIsVirtual;
  const CXXRecordDecl *LayoutClass;
  ASTContext &Context;
  const NocturneFinalOverriders Overriders;

  llvm::DenseMap<const CXXRecordDecl *, NocturneVCallOffsetMap>
      VCallOffsetsForVBases;
  VBaseOffsetOffsetsMapTy VBaseOffsetOffsets;
  SmallVector<VTableComponent, 64> Components;
  AddressPointsMapTy AddressPoints;

  struct MethodInfo {
    CharUnits BaseOffset = CharUnits::Zero();
    CharUnits BaseOffsetInLayoutClass = CharUnits::Zero();
    uint64_t VTableIndex = 0;

    MethodInfo() = default;
    MethodInfo(CharUnits BaseOffset, CharUnits BaseOffsetInLayoutClass,
               uint64_t VTableIndex)
        : BaseOffset(BaseOffset),
          BaseOffsetInLayoutClass(BaseOffsetInLayoutClass),
          VTableIndex(VTableIndex) {}
  };

  llvm::DenseMap<const CXXMethodDecl *, MethodInfo> MethodInfoMap;
  MethodVTableIndicesTy MethodVTableIndices;
  VTableThunksMapTy VTableThunks;
  ThunksMapTy Thunks;

  using VisitedVirtualBasesSetTy = llvm::SmallPtrSet<const CXXRecordDecl *, 4>;
  VisitedVirtualBasesSetTy PrimaryVirtualBases;

  bool isBuildingConstructorVTable() const {
    return MostDerivedClass != LayoutClass;
  }

  void addThunk(const CXXMethodDecl *MD, const ThunkInfo &Thunk) {
    assert(!isBuildingConstructorVTable() &&
           "Cannot record thunks for construction vtable");
    ThunkInfoVectorTy &Vec = Thunks[MD];
    if (!llvm::is_contained(Vec, Thunk))
      Vec.push_back(Thunk);
  }

  ReturnAdjustment computeReturnAdjustment(NocturneBaseOffset Offset) {
    ReturnAdjustment Adj;
    if (!Offset.isEmpty()) {
      if (Offset.VirtualBase) {
        int64_t VBaseOff = 0;
        if (Offset.DerivedClass == MostDerivedClass) {
          VBaseOff = VBaseOffsetOffsets.lookup(Offset.VirtualBase).getQuantity();
        } else {
          VBaseOff = VTables
                         .getVirtualBaseOffsetOffset(Offset.DerivedClass,
                                                     Offset.VirtualBase)
                         .getQuantity();
        }
        setVBaseOffsetSlot(Adj, VBaseOff);
      }
      Adj.NonVirtual = Offset.NonVirtualOffset.getQuantity();
    }
    return Adj;
  }

  NocturneBaseOffset
  computeThisAdjustmentBaseOffset(BaseSubobject Base,
                                  BaseSubobject Derived) const {
    const CXXRecordDecl *BaseRD = Base.getBase();
    const CXXRecordDecl *DerivedRD = Derived.getBase();

    CXXBasePaths Paths(/*FindAmbiguities=*/true, /*RecordPaths=*/true,
                       /*DetectVirtual=*/true);
    if (!DerivedRD->isDerivedFrom(BaseRD, Paths))
      llvm_unreachable("Derived class must inherit from base class");

    for (const CXXBasePath &Path : Paths) {
      NocturneBaseOffset Offset = computeBaseOffset(Context, DerivedRD, Path);
      CharUnits OffsetToBaseSubobject = Offset.NonVirtualOffset;

      if (Offset.VirtualBase) {
        const ASTRecordLayout &LayoutClassLayout =
            Context.getASTRecordLayout(LayoutClass);
        OffsetToBaseSubobject +=
            LayoutClassLayout.getVBaseClassOffset(Offset.VirtualBase);
      } else {
        OffsetToBaseSubobject += Derived.getBaseOffset();
      }

      if (OffsetToBaseSubobject == Base.getBaseOffset()) {
        Offset.NonVirtualOffset = -Offset.NonVirtualOffset;
        return Offset;
      }
    }
    return NocturneBaseOffset();
  }

  ThisAdjustment
  computeThisAdjustment(const CXXMethodDecl *MD,
                        CharUnits BaseOffsetInLayoutClass,
                        NocturneFinalOverriders::OverriderInfo Overrider) {
    if (Overrider.Method->isPureVirtual())
      return ThisAdjustment();

    BaseSubobject OverriddenSubobj(MD->getParent(), BaseOffsetInLayoutClass);
    BaseSubobject OverriderSubobj(Overrider.Method->getParent(),
                                  Overrider.Offset);

    NocturneBaseOffset Offset =
        computeThisAdjustmentBaseOffset(OverriddenSubobj, OverriderSubobj);
    if (Offset.isEmpty())
      return ThisAdjustment();

    ThisAdjustment Adj;
    if (Offset.VirtualBase) {
      NocturneVCallOffsetMap &VCallOffsets =
          VCallOffsetsForVBases[Offset.VirtualBase];
      if (VCallOffsets.empty()) {
        NocturneVCallAndVBaseOffsetBuilder Builder(
            MostDerivedClass, MostDerivedClass, /*Overriders=*/nullptr,
            BaseSubobject(Offset.VirtualBase, CharUnits::Zero()),
            /*BaseIsVirtual=*/true, CharUnits::Zero());
        VCallOffsets = Builder.getVCallOffsets();
      }
      setVCallOffsetSlot(Adj,
                         VCallOffsets.getVCallOffsetOffset(MD).getQuantity());
    }

    Adj.NonVirtual = Offset.NonVirtualOffset.getQuantity();
    return Adj;
  }

  void computeThisAdjustments() {
    for (const auto &MI : MethodInfoMap) {
      const CXXMethodDecl *MD = MI.first;
      const MethodInfo &Info = MI.second;

      uint64_t VTableIndex = Info.VTableIndex;
      if (Components[VTableIndex].getKind() ==
          VTableComponent::CK_UnusedFunctionPointer)
        continue;

      NocturneFinalOverriders::OverriderInfo Overrider =
          Overriders.getOverrider(MD, Info.BaseOffset);

      if (Info.BaseOffsetInLayoutClass == Overrider.Offset &&
          VTableThunks.lookup(VTableIndex).Return.isEmpty())
        continue;

      ThisAdjustment ThisAdj =
          computeThisAdjustment(MD, Info.BaseOffsetInLayoutClass, Overrider);
      if (ThisAdj.isEmpty())
        continue;

      auto SetThisAdj = [&](uint64_t Idx) {
        auto [It, Inserted] = VTableThunks.try_emplace(Idx);
        if (Inserted) {
          const CXXMethodDecl *OrigMD = VTables.findOriginalMethodInMap(MD);
          It->second.Method = OrigMD;
          It->second.ThisType = OrigMD->getThisType().getTypePtr();
        }
        It->second.This = ThisAdj;
      };

      SetThisAdj(VTableIndex);
      if (isa<CXXDestructorDecl>(MD))
        SetThisAdj(VTableIndex + 1);
    }

    MethodInfoMap.clear();
    if (isBuildingConstructorVTable())
      return;

    for (const auto &TI : VTableThunks) {
      const VTableComponent &Comp = Components[TI.first];
      const ThunkInfo &Thunk = TI.second;
      const CXXMethodDecl *MD = nullptr;

      switch (Comp.getKind()) {
      case VTableComponent::CK_FunctionPointer:
        MD = Comp.getFunctionDecl();
        break;
      case VTableComponent::CK_CompleteDtorPointer:
        MD = Comp.getDestructorDecl();
        break;
      case VTableComponent::CK_DeletingDtorPointer:
        continue;
      default:
        llvm_unreachable("Unexpected vtable component for thunk");
      }

      if (MD->getParent() == MostDerivedClass)
        addThunk(MD, Thunk);
    }
  }

  void addMethod(const CXXMethodDecl *MD, ReturnAdjustment ReturnAdj) {
    if (const auto *DD = dyn_cast<CXXDestructorDecl>(MD)) {
      assert(ReturnAdj.isEmpty() && "Destructor cannot have return adjustment");
      Components.push_back(VTableComponent::MakeCompleteDtor(DD));
      Components.push_back(VTableComponent::MakeDeletingDtor(DD));
    } else {
      if (!ReturnAdj.isEmpty())
        VTableThunks[Components.size()].Return = ReturnAdj;
      Components.push_back(VTableComponent::MakeFunction(MD));
    }
  }

  bool isOverriderUsed(const CXXMethodDecl *Overrider,
                       CharUnits BaseOffsetInLayoutClass,
                       const CXXRecordDecl *FirstBaseInPrimaryChain,
                       CharUnits FirstBaseOffsetInLayoutClass) const {
    if (BaseOffsetInLayoutClass == FirstBaseOffsetInLayoutClass)
      return true;
    if (Overrider->getParent() == FirstBaseInPrimaryChain)
      return true;

    PrimaryBasesSetVectorTy PrimaryBases;
    const CXXRecordDecl *RD = FirstBaseInPrimaryChain;
    PrimaryBases.insert(RD);

    while (true) {
      const ASTRecordLayout &Layout = Context.getASTRecordLayout(RD);
      const CXXRecordDecl *PrimaryBase = Layout.getPrimaryBase();
      if (!PrimaryBase)
        break;

      if (Layout.isPrimaryBaseVirtual()) {
        assert(Layout.getVBaseClassOffset(PrimaryBase).isZero() &&
               "Primary virtual base must be at offset 0");
        const ASTRecordLayout &LayoutClassLayout =
            Context.getASTRecordLayout(LayoutClass);
        if (LayoutClassLayout.getVBaseClassOffset(PrimaryBase) !=
            FirstBaseOffsetInLayoutClass)
          break;
      } else {
        assert(Layout.getBaseClassOffset(PrimaryBase).isZero() &&
               "Primary base must be at offset 0");
      }

      if (!PrimaryBases.insert(PrimaryBase))
        llvm_unreachable("Duplicate primary base");
      RD = PrimaryBase;
    }

    return overridesIndirectMethodInBases(Overrider, PrimaryBases);
  }

  void addMethods(BaseSubobject Base, CharUnits BaseOffsetInLayoutClass,
                  const CXXRecordDecl *FirstBaseInPrimaryChain,
                  CharUnits FirstBaseOffsetInLayoutClass,
                  PrimaryBasesSetVectorTy &PrimaryBases) {
    const CXXRecordDecl *RD = Base.getBase();
    const ASTRecordLayout &Layout = Context.getASTRecordLayout(RD);

    if (const CXXRecordDecl *PrimaryBase = Layout.getPrimaryBase()) {
      CharUnits PrimaryBaseOffset;
      CharUnits PrimaryBaseOffsetInLayoutClass;

      if (Layout.isPrimaryBaseVirtual()) {
        assert(Layout.getVBaseClassOffset(PrimaryBase).isZero() &&
               "Primary virtual base must be at offset 0");
        const ASTRecordLayout &MostDerivedLayout =
            Context.getASTRecordLayout(MostDerivedClass);
        PrimaryBaseOffset = MostDerivedLayout.getVBaseClassOffset(PrimaryBase);

        const ASTRecordLayout &LayoutClassLayout =
            Context.getASTRecordLayout(LayoutClass);
        PrimaryBaseOffsetInLayoutClass =
            LayoutClassLayout.getVBaseClassOffset(PrimaryBase);
      } else {
        assert(Layout.getBaseClassOffset(PrimaryBase).isZero() &&
               "Primary base must be at offset 0");
        PrimaryBaseOffset = Base.getBaseOffset();
        PrimaryBaseOffsetInLayoutClass = BaseOffsetInLayoutClass;
      }

      addMethods(BaseSubobject(PrimaryBase, PrimaryBaseOffset),
                 PrimaryBaseOffsetInLayoutClass, FirstBaseInPrimaryChain,
                 FirstBaseOffsetInLayoutClass, PrimaryBases);
      if (!PrimaryBases.insert(PrimaryBase))
        llvm_unreachable("Duplicate primary base");
    }

    SmallVector<const CXXMethodDecl *, 8> NewVirtualFunctions;
    SmallVector<const CXXMethodDecl *, 4> NewImplicitVirtualFunctions;

    for (const CXXMethodDecl *MD : RD->methods()) {
      if (!VTableContextBase::hasVtableSlot(MD))
        continue;
      MD = MD->getCanonicalDecl();

      NocturneFinalOverriders::OverriderInfo Overrider =
          Overriders.getOverrider(MD, Base.getBaseOffset());

      if (const CXXMethodDecl *OverriddenMD =
              findNearestOverriddenMethod(MD, PrimaryBases)) {
        if (computeReturnAdjustmentBaseOffset(Context, MD, OverriddenMD)
                .isEmpty()) {
          VTables.setOriginalMethod(MD, OverriddenMD);

          assert(MethodInfoMap.count(OverriddenMD) &&
                 "Overridden method not in MethodInfoMap");
          MethodInfo OverriddenInfo = MethodInfoMap[OverriddenMD];
          MethodInfo Info(Base.getBaseOffset(), BaseOffsetInLayoutClass,
                          OverriddenInfo.VTableIndex);

          assert(!MethodInfoMap.count(MD) && "Duplicate MethodInfo entry");
          MethodInfoMap.insert({MD, Info});
          MethodInfoMap.erase(OverriddenMD);

          if (!isBuildingConstructorVTable() && OverriddenMD != MD) {
            ThisAdjustment ThisAdj = computeThisAdjustment(
                OverriddenMD, BaseOffsetInLayoutClass, Overrider);
            if (getVCallOffsetSlot(ThisAdj) != 0 &&
                Overrider.Method->getParent() == MostDerivedClass) {
              NocturneBaseOffset RetOff = computeReturnAdjustmentBaseOffset(
                  Context, Overrider.Method, MD);
              ReturnAdjustment RetAdj = computeReturnAdjustment(RetOff);
              addThunk(Overrider.Method,
                       ThunkInfo(ThisAdj, RetAdj,
                                 OverriddenMD->getThisType().getTypePtr()));
            }
          }
          continue;
        }
      }

      if (MD->isImplicit())
        NewImplicitVirtualFunctions.push_back(MD);
      else
        NewVirtualFunctions.push_back(MD);
    }

    llvm::stable_sort(
        NewImplicitVirtualFunctions,
        [](const CXXMethodDecl *A, const CXXMethodDecl *B) {
          if (A == B)
            return false;
          if (A->isCopyAssignmentOperator() != B->isCopyAssignmentOperator())
            return A->isCopyAssignmentOperator();
          if (A->isMoveAssignmentOperator() != B->isMoveAssignmentOperator())
            return A->isMoveAssignmentOperator();
          if (isa<CXXDestructorDecl>(A) != isa<CXXDestructorDecl>(B))
            return isa<CXXDestructorDecl>(A);
          return false;
        });

    NewVirtualFunctions.append(NewImplicitVirtualFunctions.begin(),
                               NewImplicitVirtualFunctions.end());

    for (const CXXMethodDecl *MD : NewVirtualFunctions) {
      NocturneFinalOverriders::OverriderInfo Overrider =
          Overriders.getOverrider(MD, Base.getBaseOffset());

      MethodInfo Info(Base.getBaseOffset(), BaseOffsetInLayoutClass,
                      Components.size());
      assert(!MethodInfoMap.count(MD) && "Duplicate MethodInfo entry");
      MethodInfoMap.insert({MD, Info});

      const CXXMethodDecl *OverriderMD = Overrider.Method;
      if (!isOverriderUsed(OverriderMD, BaseOffsetInLayoutClass,
                           FirstBaseInPrimaryChain,
                           FirstBaseOffsetInLayoutClass)) {
        Components.push_back(VTableComponent::MakeUnusedFunction(OverriderMD));
        continue;
      }

      NocturneBaseOffset RetOff;
      if (!OverriderMD->isPureVirtual())
        RetOff = computeReturnAdjustmentBaseOffset(Context, OverriderMD, MD);
      ReturnAdjustment RetAdj = computeReturnAdjustment(RetOff);

      if (!RetAdj.isEmpty()) {
        ThunkInfo &VTT = VTableThunks[Components.size()];
        VTT.Method = MD;
        VTT.ThisType = MD->getThisType().getTypePtr();
      }

      addMethod(OverriderMD, RetAdj);
    }
  }

  void layoutPrimaryAndSecondaryVTables(BaseSubobject Base,
                                        bool BaseIsMorallyVirtual,
                                        bool BaseIsVirtualInLayoutClass,
                                        CharUnits OffsetInLayoutClass) {
    assert(Base.getBase()->isDynamicClass() && "Class must have a vtable");

    unsigned VTableIndex = Components.size();
    VTableIndices.push_back(VTableIndex);

    // 1. Vcall & vbase offsets at V - 16 - 8k (k >= 1).
    NocturneVCallAndVBaseOffsetBuilder Builder(
        MostDerivedClass, LayoutClass, &Overriders, Base,
        BaseIsVirtualInLayoutClass, OffsetInLayoutClass);
    Components.append(Builder.components_begin(), Builder.components_end());

    if (BaseIsVirtualInLayoutClass && !Builder.getVCallOffsets().empty()) {
      NocturneVCallOffsetMap &VCallOffsets =
          VCallOffsetsForVBases[Base.getBase()];
      if (VCallOffsets.empty())
        VCallOffsets = Builder.getVCallOffsets();
    }

    if (Base.getBase() == MostDerivedClass)
      VBaseOffsetOffsets = Builder.getVBaseOffsetOffsets();

    // 2. offset_to_top at V - 16.
    CharUnits OffsetToTop = MostDerivedClassOffset - OffsetInLayoutClass;
    Components.push_back(VTableComponent::MakeOffsetToTop(OffsetToTop));

    // 3. RTTI slot at V - 8 (always present in Nocturne ABI; CodeGen emits 0
    //    when RTTI is disabled).
    Components.push_back(VTableComponent::MakeRTTI(MostDerivedClass));

    // 4. Address point V: virtual function entries start at V + 0.
    uint64_t AddressPoint = Components.size();

    PrimaryBasesSetVectorTy PrimaryBases;
    addMethods(Base, OffsetInLayoutClass, Base.getBase(), OffsetInLayoutClass,
               PrimaryBases);

    const CXXRecordDecl *RD = Base.getBase();
    if (RD == MostDerivedClass) {
      assert(MethodVTableIndices.empty());
      for (const auto &I : MethodInfoMap) {
        const CXXMethodDecl *MD = I.first;
        const MethodInfo &MI = I.second;
        if (const auto *DD = dyn_cast<CXXDestructorDecl>(MD)) {
          MethodVTableIndices[GlobalDecl(DD, Dtor_Complete)] =
              MI.VTableIndex - AddressPoint;
          MethodVTableIndices[GlobalDecl(DD, Dtor_Deleting)] =
              MI.VTableIndex + 1 - AddressPoint;
        } else {
          MethodVTableIndices[MD] = MI.VTableIndex - AddressPoint;
        }
      }
    }

    computeThisAdjustments();

    while (true) {
      AddressPoints.insert(
          {BaseSubobject(RD, OffsetInLayoutClass),
           VTableLayout::AddressPointLocation{
               static_cast<unsigned>(VTableIndices.size() - 1),
               static_cast<unsigned>(AddressPoint - VTableIndex)}});

      const ASTRecordLayout &Layout = Context.getASTRecordLayout(RD);
      const CXXRecordDecl *PrimaryBase = Layout.getPrimaryBase();
      if (!PrimaryBase)
        break;

      if (Layout.isPrimaryBaseVirtual()) {
        const ASTRecordLayout &LayoutClassLayout =
            Context.getASTRecordLayout(LayoutClass);
        if (LayoutClassLayout.getVBaseClassOffset(PrimaryBase) !=
            OffsetInLayoutClass)
          break;
      }
      RD = PrimaryBase;
    }

    layoutSecondaryVTables(Base, BaseIsMorallyVirtual, OffsetInLayoutClass);
  }

  void layoutSecondaryVTables(BaseSubobject Base, bool BaseIsMorallyVirtual,
                              CharUnits OffsetInLayoutClass) {
    const CXXRecordDecl *RD = Base.getBase();
    const ASTRecordLayout &Layout = Context.getASTRecordLayout(RD);
    const CXXRecordDecl *PrimaryBase = Layout.getPrimaryBase();

    for (const CXXBaseSpecifier &B : RD->bases()) {
      if (B.isVirtual())
        continue;

      const CXXRecordDecl *BaseDecl = B.getType()->getAsCXXRecordDecl();
      if (!BaseDecl->isDynamicClass())
        continue;

      if (isBuildingConstructorVTable() && !BaseIsMorallyVirtual &&
          !BaseDecl->getNumVBases())
        continue;

      CharUnits RelOffset = Layout.getBaseClassOffset(BaseDecl);
      CharUnits BaseOffset = Base.getBaseOffset() + RelOffset;
      CharUnits BaseOffsetInLayoutClass = OffsetInLayoutClass + RelOffset;

      if (BaseDecl == PrimaryBase) {
        layoutSecondaryVTables(BaseSubobject(BaseDecl, BaseOffset),
                               BaseIsMorallyVirtual, BaseOffsetInLayoutClass);
        continue;
      }

      layoutPrimaryAndSecondaryVTables(BaseSubobject(BaseDecl, BaseOffset),
                                       BaseIsMorallyVirtual,
                                       /*BaseIsVirtualInLayoutClass=*/false,
                                       BaseOffsetInLayoutClass);
    }
  }

  void determinePrimaryVirtualBases(const CXXRecordDecl *RD,
                                    CharUnits OffsetInLayoutClass,
                                    VisitedVirtualBasesSetTy &VBases) {
    const ASTRecordLayout &Layout = Context.getASTRecordLayout(RD);

    if (const CXXRecordDecl *PrimaryBase = Layout.getPrimaryBase()) {
      if (Layout.isPrimaryBaseVirtual()) {
        bool IsPrimaryVBase = true;
        if (isBuildingConstructorVTable()) {
          const ASTRecordLayout &LayoutClassLayout =
              Context.getASTRecordLayout(LayoutClass);
          if (LayoutClassLayout.getVBaseClassOffset(PrimaryBase) !=
              OffsetInLayoutClass)
            IsPrimaryVBase = false;
        }
        if (IsPrimaryVBase)
          PrimaryVirtualBases.insert(PrimaryBase);
      }
    }

    for (const CXXBaseSpecifier &B : RD->bases()) {
      const CXXRecordDecl *BaseDecl = B.getType()->getAsCXXRecordDecl();
      CharUnits BaseOffsetInLayoutClass;

      if (B.isVirtual()) {
        if (!VBases.insert(BaseDecl).second)
          continue;
        const ASTRecordLayout &LayoutClassLayout =
            Context.getASTRecordLayout(LayoutClass);
        BaseOffsetInLayoutClass =
            LayoutClassLayout.getVBaseClassOffset(BaseDecl);
      } else {
        BaseOffsetInLayoutClass =
            OffsetInLayoutClass + Layout.getBaseClassOffset(BaseDecl);
      }

      determinePrimaryVirtualBases(BaseDecl, BaseOffsetInLayoutClass, VBases);
    }
  }

  void layoutVTablesForVirtualBases(const CXXRecordDecl *RD,
                                    VisitedVirtualBasesSetTy &VBases) {
    for (const CXXBaseSpecifier &B : RD->bases()) {
      const CXXRecordDecl *BaseDecl = B.getType()->getAsCXXRecordDecl();

      if (B.isVirtual() && BaseDecl->isDynamicClass() &&
          !PrimaryVirtualBases.count(BaseDecl) &&
          VBases.insert(BaseDecl).second) {
        const ASTRecordLayout &MostDerivedLayout =
            Context.getASTRecordLayout(MostDerivedClass);
        CharUnits BaseOffset = MostDerivedLayout.getVBaseClassOffset(BaseDecl);

        const ASTRecordLayout &LayoutClassLayout =
            Context.getASTRecordLayout(LayoutClass);
        CharUnits BaseOffsetInLayoutClass =
            LayoutClassLayout.getVBaseClassOffset(BaseDecl);

        layoutPrimaryAndSecondaryVTables(BaseSubobject(BaseDecl, BaseOffset),
                                         /*BaseIsMorallyVirtual=*/true,
                                         /*BaseIsVirtualInLayoutClass=*/true,
                                         BaseOffsetInLayoutClass);
      }

      if (BaseDecl->getNumVBases())
        layoutVTablesForVirtualBases(BaseDecl, VBases);
    }
  }

  void layoutVTable() {
    layoutPrimaryAndSecondaryVTables(
        BaseSubobject(MostDerivedClass, CharUnits::Zero()),
        /*BaseIsMorallyVirtual=*/false, MostDerivedClassIsVirtual,
        MostDerivedClassOffset);

    VisitedVirtualBasesSetTy VBases;
    determinePrimaryVirtualBases(MostDerivedClass, MostDerivedClassOffset,
                                 VBases);
    VBases.clear();
    layoutVTablesForVirtualBases(MostDerivedClass, VBases);
  }

public:
  VTableLayout::VTableIndicesTy VTableIndices;

  NocturneVTableBuilder(ASTContext &Context, NocturneVTableContext &VTables,
                        const CXXRecordDecl *MostDerivedClass,
                        CharUnits MostDerivedClassOffset,
                        bool MostDerivedClassIsVirtual,
                        const CXXRecordDecl *LayoutClass)
      : VTables(VTables), MostDerivedClass(MostDerivedClass),
        MostDerivedClassOffset(MostDerivedClassOffset),
        MostDerivedClassIsVirtual(MostDerivedClassIsVirtual),
        LayoutClass(LayoutClass), Context(Context),
        Overriders(MostDerivedClass, MostDerivedClassOffset, LayoutClass) {
    assert(Context.getTargetInfo().getCXXABI().isNocturne());
    layoutVTable();

    if (Context.getLangOpts().DumpVTableLayouts)
      dumpLayout(llvm::outs());
  }

  ThunksMapTy::const_iterator thunks_begin() const { return Thunks.begin(); }
  ThunksMapTy::const_iterator thunks_end() const { return Thunks.end(); }

  const VBaseOffsetOffsetsMapTy &getVBaseOffsetOffsets() const {
    return VBaseOffsetOffsets;
  }

  const AddressPointsMapTy &getAddressPoints() const { return AddressPoints; }

  MethodVTableIndicesTy::const_iterator vtable_indices_begin() const {
    return MethodVTableIndices.begin();
  }
  MethodVTableIndicesTy::const_iterator vtable_indices_end() const {
    return MethodVTableIndices.end();
  }

  ArrayRef<VTableComponent> vtable_components() const { return Components; }

  VTableThunksMapTy::const_iterator vtable_thunks_begin() const {
    return VTableThunks.begin();
  }
  VTableThunksMapTy::const_iterator vtable_thunks_end() const {
    return VTableThunks.end();
  }

  void dumpLayout(raw_ostream &Out) const {
    if (isBuildingConstructorVTable()) {
      Out << "Nocturne construction vtable for ('";
      MostDerivedClass->printQualifiedName(Out);
      Out << "', " << MostDerivedClassOffset.getQuantity() << ") in '";
      LayoutClass->printQualifiedName(Out);
    } else {
      Out << "Nocturne vtable for '";
      MostDerivedClass->printQualifiedName(Out);
    }
    Out << "' (" << Components.size() << " 64-bit slots).\n";

    std::multimap<uint64_t, BaseSubobject> AddressPointsByIndex;
    for (const auto &AP : AddressPoints) {
      uint64_t Idx =
          VTableIndices[AP.second.VTableIndex] + AP.second.AddressPointIndex;
      AddressPointsByIndex.insert({Idx, AP.first});
    }

    for (unsigned I = 0, E = Components.size(); I != E; ++I) {
      Out << llvm::format("%4u | ", I);
      const VTableComponent &Comp = Components[I];

      switch (Comp.getKind()) {
      case VTableComponent::CK_VCallOffset:
        Out << "vcall_offset (" << Comp.getVCallOffset().getQuantity() << ")";
        break;
      case VTableComponent::CK_VBaseOffset:
        Out << "vbase_offset (" << Comp.getVBaseOffset().getQuantity() << ")";
        break;
      case VTableComponent::CK_OffsetToTop:
        Out << "offset_to_top (" << Comp.getOffsetToTop().getQuantity() << ")";
        break;
      case VTableComponent::CK_RTTI:
        Comp.getRTTIDecl()->printQualifiedName(Out);
        Out << " RTTI (relative64)";
        break;
      case VTableComponent::CK_FunctionPointer: {
        const CXXMethodDecl *MD = Comp.getFunctionDecl();
        Out << PredefinedExpr::ComputeName(
            PredefinedIdentKind::PrettyFunctionNoVirtual, MD);
        if (MD->isPureVirtual())
          Out << " [pure]";
        if (MD->isDeleted())
          Out << " [deleted]";
        break;
      }
      case VTableComponent::CK_CompleteDtorPointer:
      case VTableComponent::CK_DeletingDtorPointer: {
        const CXXDestructorDecl *DD = Comp.getDestructorDecl();
        DD->printQualifiedName(Out);
        Out << (Comp.getKind() == VTableComponent::CK_CompleteDtorPointer
                    ? "() [complete]"
                    : "() [deleting]");
        if (DD->isPureVirtual())
          Out << " [pure]";
        break;
      }
      case VTableComponent::CK_UnusedFunctionPointer:
        Out << "[unused] "
            << PredefinedExpr::ComputeName(
                   PredefinedIdentKind::PrettyFunctionNoVirtual,
                   Comp.getUnusedFunctionDecl());
        break;
      }
      Out << '\n';

      uint64_t NextIndex = static_cast<uint64_t>(I) + 1;
      auto Range = AddressPointsByIndex.equal_range(NextIndex);
      if (Range.first != Range.second) {
        std::set<std::string> Names;
        CharUnits BaseOff = Range.first->second.getBaseOffset();
        for (auto It = Range.first; It != Range.second; ++It)
          Names.insert(It->second.getBase()->getQualifiedNameAsString());
        for (const std::string &Name : Names)
          Out << "       -- (" << Name << ", " << BaseOff.getQuantity()
              << ") address point --\n";
      }
    }
    Out << '\n';
  }
};

static std::unique_ptr<VTableLayout>
createNocturneVTableLayout(const NocturneVTableBuilder &Builder) {
  SmallVector<VTableLayout::VTableThunkTy, 4> VTableThunks(
      Builder.vtable_thunks_begin(), Builder.vtable_thunks_end());
  return std::make_unique<VTableLayout>(
      Builder.VTableIndices, Builder.vtable_components(), VTableThunks,
      Builder.getAddressPoints());
}

} // end anonymous namespace

//===----------------------------------------------------------------------===//
// NocturneVTableContext implementation
//===----------------------------------------------------------------------===//

NocturneVTableContext::NocturneVTableContext(ASTContext &Context)
    : VTableContextBase(/*MS=*/false, /*Nocturne=*/true), Context(Context) {
  assert(this->Context.getTargetInfo().getCXXABI().isNocturne());
}

NocturneVTableContext::~NocturneVTableContext() = default;

void NocturneVTableContext::computeVTableRelatedInformation(
    const CXXRecordDecl *RD) {
  std::unique_ptr<const VTableLayout> &Entry = VTableLayouts[RD];
  if (Entry)
    return;

  NocturneVTableBuilder Builder(Context, *this, RD, CharUnits::Zero(),
                                /*MostDerivedClassIsVirtual=*/false, RD);
  Entry = createNocturneVTableLayout(Builder);

  MethodVTableIndices.insert(Builder.vtable_indices_begin(),
                             Builder.vtable_indices_end());
  Thunks.insert(Builder.thunks_begin(), Builder.thunks_end());

  if (!RD->getNumVBases())
    return;

  const CXXRecordDecl *FirstVBase =
      RD->vbases_begin()->getType()->getAsCXXRecordDecl();
  if (VirtualBaseClassOffsetOffsets.count({RD, FirstVBase}))
    return;

  for (const auto &Pair : Builder.getVBaseOffsetOffsets())
    VirtualBaseClassOffsetOffsets.insert({{RD, Pair.first}, Pair.second});
}

std::unique_ptr<VTableLayout>
NocturneVTableContext::createConstructionVTableLayout(
    const CXXRecordDecl *MostDerivedClass, CharUnits MostDerivedClassOffset,
    bool MostDerivedClassIsVirtual, const CXXRecordDecl *LayoutClass) {
  NocturneVTableBuilder Builder(Context, *this, MostDerivedClass,
                                MostDerivedClassOffset,
                                MostDerivedClassIsVirtual, LayoutClass);
  return createNocturneVTableLayout(Builder);
}

uint64_t NocturneVTableContext::getMethodVTableIndex(GlobalDecl GD) {
  GD = GD.getCanonicalDecl();
  auto It = MethodVTableIndices.find(GD);
  if (It != MethodVTableIndices.end())
    return It->second;

  const CXXRecordDecl *RD = cast<CXXMethodDecl>(GD.getDecl())->getParent();
  computeVTableRelatedInformation(RD);

  It = MethodVTableIndices.find(GD);
  assert(It != MethodVTableIndices.end() && "Missing Nocturne vtable index");
  return It->second;
}

CharUnits
NocturneVTableContext::getVirtualBaseOffsetOffset(const CXXRecordDecl *RD,
                                                  const CXXRecordDecl *VBase) {
  ClassPairTy Key(RD, VBase);
  auto It = VirtualBaseClassOffsetOffsets.find(Key);
  if (It != VirtualBaseClassOffsetOffsets.end())
    return It->second;

  NocturneVCallAndVBaseOffsetBuilder Builder(
      RD, RD, /*Overriders=*/nullptr, BaseSubobject(RD, CharUnits::Zero()),
      /*BaseIsVirtual=*/false, CharUnits::Zero());

  for (const auto &Pair : Builder.getVBaseOffsetOffsets())
    VirtualBaseClassOffsetOffsets.insert({{RD, Pair.first}, Pair.second});

  It = VirtualBaseClassOffsetOffsets.find(Key);
  assert(It != VirtualBaseClassOffsetOffsets.end() &&
         "Missing Nocturne vbase offset offset");
  return It->second;
}

GlobalDecl NocturneVTableContext::findOriginalMethod(GlobalDecl GD) {
  const auto *MD = cast<CXXMethodDecl>(GD.getDecl());
  computeVTableRelatedInformation(MD->getParent());
  const CXXMethodDecl *OriginalMD = findOriginalMethodInMap(MD);

  if (const auto *DD = dyn_cast<CXXDestructorDecl>(OriginalMD))
    return GlobalDecl(DD, GD.getDtorType());
  return OriginalMD;
}

const CXXMethodDecl *NocturneVTableContext::findOriginalMethodInMap(
    const CXXMethodDecl *MD) const {
  while (true) {
    auto It = OriginalMethodMap.find(MD);
    if (It == OriginalMethodMap.end())
      break;
    MD = It->second;
  }
  return MD;
}
