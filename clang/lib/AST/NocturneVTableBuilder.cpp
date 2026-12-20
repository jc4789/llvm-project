//===--- NocturneVTableBuilder.cpp - Nocturne OS Native VTable Builder ----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Implements the 100% native Nocturne C++ ABI 1-load inline vtable layout
// builder and NocturneVTableContext specified in docs/nocturne-cxx-abi.md §3.
//
// Every sub-vtable has its address point (`vptr`) directly at `methods[0]`
// (`AddressPointIndex` within the sub-vtable):
//   [vptr - 24 - 8*k] : inline vbase / vcall offsets (int64_t, prefix-stable)
//   [vptr - 16]       : offset_to_top (int64_t)
//   [vptr - 8]        : type_rel (64-bit self-relative RTTI, 0 if -fno-rtti)
//   [vptr + 8*i]      : methods[i] (64-bit self-relative; 1 unified dtor slot)
//
// All slots are 64-bit (8 bytes). Virtual destructors occupy ONLY ONE slot
// (`CK_CompleteDtorPointer`, never `CK_DeletingDtorPointer`).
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

/// Every Nocturne vtable slot is 64 bits (8 bytes).
static constexpr int64_t NocturneSlotBytes = 8;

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

/// Maps virtual methods of a virtual base to their negative byte offset from
/// `vptr` (`-24, -32, ...`) where their inline vcall offset slot lives.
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
    assert(OffsetOffset.getQuantity() < 0 &&
           "Inline vcall offset must be negative relative to vptr");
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
    llvm_unreachable("Missing Nocturne inline vcall offset");
  }

  bool empty() const { return Offsets.empty(); }
};

/// Builds the inline negative-offset vbase/vcall prefix before `offset_to_top`
/// (`[vptr - 16]`) and `type_rel` (`[vptr - 8]`) for a single Nocturne
/// sub-vtable (docs/nocturne-cxx-abi.md §3).
///
/// Primary base chains are traversed first and assigned monotonically more
/// negative byte offsets (`-24, -32, -40, ...`) from `vptr = &methods[0]`.
/// `RawComponents` collects entries in discovery order (`k = 0, 1, ...` at
/// byte offset `-24 - 8*k`); callers emit `llvm::reverse(RawComponents)`
/// immediately before `CK_OffsetToTop` and `CK_RTTI` so derived sub-vtables
/// preserve all base offsets at identical negative byte offsets from `vptr`.
class NocturneInlineOffsetBuilder {
public:
  using VBaseOffsetOffsetsMapTy =
      llvm::DenseMap<const CXXRecordDecl *, CharUnits>;

private:
  const CXXRecordDecl *MostDerivedClass;
  const CXXRecordDecl *LayoutClass;
  ASTContext &Context;
  const NocturneFinalOverriders *Overriders;

  /// Collected in discovery order: RawComponents[k] lives at [vptr - 24 - 8*k].
  SmallVector<VTableComponent, 8> RawComponents;
  llvm::SmallPtrSet<const CXXRecordDecl *, 4> VisitedVirtualBases;
  VBaseOffsetOffsetsMapTy VBaseOffsetOffsets;
  NocturneVCallOffsetMap VCallOffsetMap;

  /// Negative byte offset from `vptr` for the next inline entry to be added:
  /// `[vptr - 8]` is `type_rel`, `[vptr - 16]` is `offset_to_top`, so entry
  /// `k` (`RawComponents.size()`) sits at `-((k + 3) * 8)` = `-24, -32, ...`.
  CharUnits getCurrentOffsetOffset() const {
    int64_t SlotFromVPtr = -(static_cast<int64_t>(RawComponents.size()) + 3);
    return CharUnits::fromQuantity(SlotFromVPtr * NocturneSlotBytes);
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
      if (!VCallOffsetMap.addVCallOffset(MD, OffsetOffset))
        continue;

      CharUnits Offset = CharUnits::Zero();
      if (Overriders) {
        NocturneFinalOverriders::OverriderInfo Overrider =
            Overriders->getOverrider(MD, Base.getBaseOffset());
        Offset = Overrider.Offset - VBaseOffset;
      }
      RawComponents.push_back(VTableComponent::MakeVCallOffset(Offset));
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
      const CXXRecordDecl *CanonBase = BaseDecl->getCanonicalDecl();
      if (B.isVirtual() && VisitedVirtualBases.insert(CanonBase).second) {
        CharUnits OffsetOffset = getCurrentOffsetOffset();
        assert(!VBaseOffsetOffsets.count(CanonBase) &&
               "Duplicate inline vbase offset");
        VBaseOffsetOffsets.insert({CanonBase, OffsetOffset});

        CharUnits Offset =
            LayoutClassLayout.getVBaseClassOffset(BaseDecl) -
            OffsetInLayoutClass;
        RawComponents.push_back(VTableComponent::MakeVBaseOffset(Offset));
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
  NocturneInlineOffsetBuilder(const CXXRecordDecl *MostDerivedClass,
                              const CXXRecordDecl *LayoutClass,
                              const NocturneFinalOverriders *Overriders,
                              BaseSubobject Base, bool BaseIsVirtual,
                              CharUnits OffsetInLayoutClass)
      : MostDerivedClass(MostDerivedClass), LayoutClass(LayoutClass),
        Context(MostDerivedClass->getASTContext()), Overriders(Overriders) {
    addVCallAndVBaseOffsets(Base, BaseIsVirtual, OffsetInLayoutClass);
  }

  /// Inline components in memory order (lowest address to highest address,
  /// immediately preceding `CK_OffsetToTop` and `CK_RTTI`).
  SmallVectorImpl<VTableComponent>::const_reverse_iterator
  components_begin() const {
    return RawComponents.rbegin();
  }
  SmallVectorImpl<VTableComponent>::const_reverse_iterator
  components_end() const {
    return RawComponents.rend();
  }

  const NocturneVCallOffsetMap &getVCallOffsetMap() const {
    return VCallOffsetMap;
  }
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
      if (OverriddenMD->getParent()->getCanonicalDecl() ==
          PrimaryBase->getCanonicalDecl())
        return OverriddenMD->getCanonicalDecl();
  }
  return nullptr;
}

/// Standalone Nocturne 1-load inline vtable builder (docs/nocturne-cxx-abi.md §3).
class NocturneVTableBuilder {
public:
  using VBaseOffsetOffsetsMapTy =
      llvm::DenseMap<const CXXRecordDecl *, CharUnits>;
  using AddressPointsMapTy = VTableLayout::AddressPointsMapTy;
  using MethodVTableSlotsTy = llvm::DenseMap<GlobalDecl, uint64_t>;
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
  MethodVTableSlotsTy MethodVTableSlots;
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
    ThunkInfoVectorTy &Vec = Thunks[MD->getCanonicalDecl()];
    if (!llvm::is_contained(Vec, Thunk))
      Vec.push_back(Thunk);
  }

  ReturnAdjustment computeReturnAdjustment(NocturneBaseOffset Offset) {
    ReturnAdjustment Adj;
    if (!Offset.isEmpty()) {
      if (Offset.VirtualBase) {
        CharUnits VBaseOff;
        if (Offset.DerivedClass->getCanonicalDecl() ==
            MostDerivedClass->getCanonicalDecl()) {
          auto It =
              VBaseOffsetOffsets.find(Offset.VirtualBase->getCanonicalDecl());
          assert(It != VBaseOffsetOffsets.end() &&
                 "Missing Nocturne inline vbase offset");
          VBaseOff = It->second;
        } else {
          VBaseOff = VTables.getVirtualBaseOffsetOffset(Offset.DerivedClass,
                                                        Offset.VirtualBase);
        }
        assert(VBaseOff.getQuantity() < 0 &&
               "Inline vbase offset must be negative relative to vptr");
        Adj.Virtual.Nocturne.VBaseOffset = VBaseOff.getQuantity();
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
      const CXXRecordDecl *CanonVBase = Offset.VirtualBase->getCanonicalDecl();
      NocturneVCallOffsetMap &VCallMap = VCallOffsetsForVBases[CanonVBase];
      if (VCallMap.empty()) {
        NocturneInlineOffsetBuilder Builder(
            MostDerivedClass, MostDerivedClass, /*Overriders=*/nullptr,
            BaseSubobject(Offset.VirtualBase, CharUnits::Zero()),
            /*BaseIsVirtual=*/true, CharUnits::Zero());
        VCallMap = Builder.getVCallOffsetMap();
      }
      CharUnits VCallOff = VCallMap.getVCallOffsetOffset(MD);
      assert(VCallOff.getQuantity() < 0 &&
             "Inline vcall offset must be negative relative to vptr");
      Adj.Virtual.Nocturne.VCallOffset = VCallOff.getQuantity();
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

      // Single slot for both normal virtual methods and unified virtual dtors.
      auto [It, Inserted] = VTableThunks.try_emplace(VTableIndex);
      if (Inserted) {
        const CXXMethodDecl *OrigMD = VTables.findOriginalMethodInMap(MD);
        It->second.Method = OrigMD;
        It->second.ThisType = OrigMD->getThisType().getTypePtr();
      }
      It->second.This = ThisAdj;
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
      default:
        llvm_unreachable("Unexpected Nocturne vtable component for thunk");
      }

      if (MD->getParent() == MostDerivedClass)
        addThunk(MD, Thunk);
    }
  }

  void addMethod(const CXXMethodDecl *MD, ReturnAdjustment ReturnAdj) {
    if (const auto *DD = dyn_cast<CXXDestructorDecl>(MD)) {
      // Nocturne ABI §1.2 / §3: ONLY ONE vtable slot for the unified dtor.
      assert(ReturnAdj.isEmpty() && "Destructor cannot have return adjustment");
      Components.push_back(VTableComponent::MakeCompleteDtor(DD));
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
            if (ThisAdj.Virtual.Nocturne.VCallOffset != 0 &&
                Overrider.Method->getParent() == MostDerivedClass) {
              NocturneBaseOffset RetOff = computeReturnAdjustmentBaseOffset(
                  Context, Overrider.Method, MD);
              ReturnAdjustment RetAdj = computeReturnAdjustment(RetOff);
              addThunk(Overrider.Method,
                       ThunkInfo(ThisAdj, RetAdj,
                                 OverriddenMD->getThisType().getTypePtr(),
                                 VTables.findOriginalMethodInMap(OverriddenMD)));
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

    unsigned SubVTableIdx = static_cast<unsigned>(VTableIndices.size());
    uint64_t VTableStart = Components.size();
    VTableIndices.push_back(VTableStart);

    // 1. Emit inline vbase/vcall offsets at [vptr - 24 - 8*k] (reversed from
    //    discovery order so derived classes extend in the negative direction).
    NocturneInlineOffsetBuilder InlineBuilder(
        MostDerivedClass, LayoutClass, &Overriders, Base,
        BaseIsVirtualInLayoutClass, OffsetInLayoutClass);
    Components.append(InlineBuilder.components_begin(),
                      InlineBuilder.components_end());

    if (BaseIsVirtualInLayoutClass &&
        !InlineBuilder.getVCallOffsetMap().empty()) {
      const CXXRecordDecl *CanonBase = Base.getBase()->getCanonicalDecl();
      NocturneVCallOffsetMap &VCallMap = VCallOffsetsForVBases[CanonBase];
      if (VCallMap.empty())
        VCallMap = InlineBuilder.getVCallOffsetMap();
    }

    if (Base.getBase()->getCanonicalDecl() ==
        MostDerivedClass->getCanonicalDecl())
      VBaseOffsetOffsets = InlineBuilder.getVBaseOffsetOffsets();

    // 2. [vptr - 16]: offset_to_top (int64_t)
    CharUnits OffsetToTop = MostDerivedClassOffset - OffsetInLayoutClass;
    Components.push_back(VTableComponent::MakeOffsetToTop(OffsetToTop));

    // 3. [vptr - 8]: type_rel (64-bit self-relative RTTI; always present,
    //    emitted as 0 under -fno-rtti so offset_to_top stays at -16 and inline
    //    vbase/vcall offsets stay at -24, -32, ...).
    Components.push_back(VTableComponent::MakeRTTI(MostDerivedClass));

    // 4. Address point (`vptr` = &methods[0]): index within this sub-vtable.
    uint64_t AddressPoint = Components.size();
    unsigned AddressPointIndex = static_cast<unsigned>(AddressPoint - VTableStart);

    // 5. [vptr + 8*i]: methods[0..M-1] (single unified dtor slot).
    PrimaryBasesSetVectorTy PrimaryBases;
    addMethods(Base, OffsetInLayoutClass, Base.getBase(), OffsetInLayoutClass,
               PrimaryBases);

    const CXXRecordDecl *RD = Base.getBase();
    if (RD == MostDerivedClass) {
      assert(MethodVTableSlots.empty());
      for (const auto &I : MethodInfoMap) {
        const CXXMethodDecl *MD = I.first;
        const MethodInfo &MI = I.second;
        uint64_t SlotIndex = MI.VTableIndex - AddressPoint;
        if (const auto *DD = dyn_cast<CXXDestructorDecl>(MD)) {
          // Single unified destructor slot: register all dtor kinds to the
          // exact same 0-based slot index in methods[] ([vptr + 8*slot]).
          MethodVTableSlots[GlobalDecl(DD, Dtor_Unified)] = SlotIndex;
          MethodVTableSlots[GlobalDecl(DD, Dtor_Complete)] = SlotIndex;
          MethodVTableSlots[GlobalDecl(DD, Dtor_Deleting)] = SlotIndex;
          MethodVTableSlots[GlobalDecl(DD, Dtor_Base)] = SlotIndex;
        } else {
          MethodVTableSlots[GlobalDecl(MD)] = SlotIndex;
        }
      }
    }

    computeThisAdjustments();

    while (true) {
      AddressPoints.insert(
          {BaseSubobject(RD, OffsetInLayoutClass),
           VTableLayout::AddressPointLocation{SubVTableIdx,
                                              AddressPointIndex}});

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

  MethodVTableSlotsTy::const_iterator vtable_slots_begin() const {
    return MethodVTableSlots.begin();
  }
  MethodVTableSlotsTy::const_iterator vtable_slots_end() const {
    return MethodVTableSlots.end();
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
    Out << "' (" << Components.size() << " 64-bit slots, "
        << VTableIndices.size() << " sub-vtables).\n";

    std::multimap<uint64_t, std::pair<BaseSubobject, unsigned>>
        AddressPointsBySubVTable;
    for (const auto &AP : AddressPoints)
      AddressPointsBySubVTable.insert(
          {AP.second.VTableIndex, {AP.first, AP.second.AddressPointIndex}});

    for (size_t SubIdx = 0; SubIdx < VTableIndices.size(); ++SubIdx) {
      size_t Start = VTableIndices[SubIdx];
      size_t End = (SubIdx + 1 == VTableIndices.size())
                       ? Components.size()
                       : VTableIndices[SubIdx + 1];

      size_t AddressPoint = Start + 2;
      auto Range = AddressPointsBySubVTable.equal_range(SubIdx);
      if (Range.first != Range.second) {
        AddressPoint = Start + Range.first->second.second;
        std::set<std::string> Names;
        CharUnits BaseOff = Range.first->second.first.getBaseOffset();
        for (auto It = Range.first; It != Range.second; ++It)
          Names.insert(It->second.first.getBase()->getQualifiedNameAsString());
        for (const std::string &Name : Names)
          Out << "  -- sub-vtable " << SubIdx << " (" << Name << ", "
              << BaseOff.getQuantity() << ") address point (index "
              << Range.first->second.second << ") --\n";
      }

      for (size_t I = Start; I < End; ++I) {
        int64_t RelBytes =
            (static_cast<int64_t>(I) - static_cast<int64_t>(AddressPoint)) *
            NocturneSlotBytes;
        Out << llvm::format("%4zu [%+4" PRId64 "] | ", I, RelBytes);
        const VTableComponent &Comp = Components[I];

        switch (Comp.getKind()) {
        case VTableComponent::CK_VCallOffset:
          Out << "vcall_offset (" << Comp.getVCallOffset().getQuantity() << ")";
          break;
        case VTableComponent::CK_VBaseOffset:
          Out << "vbase_offset (" << Comp.getVBaseOffset().getQuantity() << ")";
          break;
        case VTableComponent::CK_OffsetToTop:
          Out << "offset_to_top (" << Comp.getOffsetToTop().getQuantity()
              << ")";
          break;
        case VTableComponent::CK_RTTI:
          Comp.getRTTIDecl()->printQualifiedName(Out);
          Out << " type_rel (relative64)";
          break;
        case VTableComponent::CK_FunctionPointer: {
          const CXXMethodDecl *MD = Comp.getFunctionDecl();
          Out << "methods[" << (I - AddressPoint) << "] "
              << PredefinedExpr::ComputeName(
                     PredefinedIdentKind::PrettyFunctionNoVirtual, MD);
          if (MD->isPureVirtual())
            Out << " [pure]";
          if (MD->isDeleted())
            Out << " [deleted]";
          break;
        }
        case VTableComponent::CK_CompleteDtorPointer: {
          const CXXDestructorDecl *DD = Comp.getDestructorDecl();
          Out << "methods[" << (I - AddressPoint) << "] ";
          DD->printQualifiedName(Out);
          Out << "() [unified]";
          if (DD->isPureVirtual())
            Out << " [pure]";
          break;
        }
        case VTableComponent::CK_DeletingDtorPointer:
          llvm_unreachable("Nocturne ABI uses a single unified dtor slot");
        case VTableComponent::CK_UnusedFunctionPointer:
          Out << "[unused] "
              << PredefinedExpr::ComputeName(
                     PredefinedIdentKind::PrettyFunctionNoVirtual,
                     Comp.getUnusedFunctionDecl());
          break;
        }

        auto ThunkIt = VTableThunks.find(I);
        if (ThunkIt != VTableThunks.end()) {
          const ThunkInfo &T = ThunkIt->second;
          Out << " [thunk: this=(nv:" << T.This.NonVirtual;
          if (T.This.Virtual.Nocturne.VCallOffset != 0)
            Out << ", vcall:" << T.This.Virtual.Nocturne.VCallOffset;
          Out << ")";
          if (!T.Return.isEmpty()) {
            Out << ", ret=(nv:" << T.Return.NonVirtual;
            if (T.Return.Virtual.Nocturne.VBaseOffset != 0)
              Out << ", vbase:" << T.Return.Virtual.Nocturne.VBaseOffset;
            Out << ")";
          }
          Out << "]";
        }
        Out << '\n';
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
  if (VTableLayouts.count(RD))
    return;

  NocturneVTableBuilder Builder(Context, *this, RD, CharUnits::Zero(),
                                /*MostDerivedClassIsVirtual=*/false, RD);
  VTableLayouts[RD] = createNocturneVTableLayout(Builder);

  MethodVTableSlots.insert(Builder.vtable_slots_begin(),
                           Builder.vtable_slots_end());
  Thunks.insert(Builder.thunks_begin(), Builder.thunks_end());

  if (!RD->getNumVBases())
    return;

  const CXXRecordDecl *CanonRD = RD->getCanonicalDecl();
  for (const auto &Pair : Builder.getVBaseOffsetOffsets())
    VirtualBaseOffsetOffsets.insert({{CanonRD, Pair.first}, Pair.second});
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

uint64_t NocturneVTableContext::getMethodVTableSlot(GlobalDecl GD) {
  GD = GD.getCanonicalDecl();
  if (const auto *DD = dyn_cast<CXXDestructorDecl>(GD.getDecl()))
    GD = GlobalDecl(DD, Dtor_Unified);

  auto It = MethodVTableSlots.find(GD);
  if (It != MethodVTableSlots.end())
    return It->second;

  const CXXRecordDecl *RD = cast<CXXMethodDecl>(GD.getDecl())->getParent();
  computeVTableRelatedInformation(RD);

  It = MethodVTableSlots.find(GD);
  assert(It != MethodVTableSlots.end() && "Missing Nocturne vtable slot");
  return It->second;
}

CharUnits NocturneVTableContext::getVirtualBaseOffsetOffset(
    const CXXRecordDecl *RD, const CXXRecordDecl *VBase) {
  ClassPairTy Key(RD->getCanonicalDecl(), VBase->getCanonicalDecl());
  auto It = VirtualBaseOffsetOffsets.find(Key);
  if (It != VirtualBaseOffsetOffsets.end())
    return It->second;

  const CXXRecordDecl *DefRD = RD->getDefinition();
  assert(DefRD && "Record must have a definition to query vbase offset");

  NocturneInlineOffsetBuilder Builder(
      DefRD, DefRD, /*Overriders=*/nullptr,
      BaseSubobject(DefRD, CharUnits::Zero()), /*BaseIsVirtual=*/false,
      CharUnits::Zero());

  const CXXRecordDecl *CanonRD = DefRD->getCanonicalDecl();
  for (const auto &Pair : Builder.getVBaseOffsetOffsets())
    VirtualBaseOffsetOffsets.insert({{CanonRD, Pair.first}, Pair.second});

  It = VirtualBaseOffsetOffsets.find(Key);
  assert(It != VirtualBaseOffsetOffsets.end() &&
         "Missing Nocturne inline virtual base offset");
  return It->second;
}

GlobalDecl NocturneVTableContext::findOriginalMethod(GlobalDecl GD) {
  const auto *MD = cast<CXXMethodDecl>(GD.getDecl());
  computeVTableRelatedInformation(MD->getParent());
  const CXXMethodDecl *OriginalMD = findOriginalMethodInMap(MD);

  if (const auto *DD = dyn_cast<CXXDestructorDecl>(OriginalMD))
    return GlobalDecl(DD, Dtor_Unified);
  return OriginalMD;
}

const CXXMethodDecl *NocturneVTableContext::findOriginalMethodInMap(
    const CXXMethodDecl *MD) const {
  MD = MD->getCanonicalDecl();
  while (true) {
    auto It = OriginalMethodMap.find(MD);
    if (It == OriginalMethodMap.end())
      break;
    MD = It->second;
  }
  return MD;
}
