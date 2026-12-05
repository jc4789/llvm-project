//===- NOSException.cpp - Nocturne の巻き戻しの表 -------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 出す塊（common/nos.h）。記録と表の中の位置は、全部 IMAGE64 の書き換えの項で
// 書く：
// - 関数の塊ごとの UNWIND の塊 nos.unwind<接尾辞>：記録 struct nos_obj_unwind
//   と、その後ろの保たれるレジスターの語。
// - 関数の CONSTANT の塊 nos.constant.unwind<接尾辞>：塊ごとの
//   struct nos_unwind_scope と struct nos_unwind_site の並び、関数で一つの
//   struct nos_unwind_clause の並び。番地を持つ語を含まないので、CONSTANT の
//   領域に置かれる。
// - 型の記録と型を照らす関数の番地を持つ語（ABSOLUTE64）の塊。語を持つ塊は
//   BOUND に置かれる。イメージの中で名前の見える物の語は REPEATABLE で、
//   イメージの中で一つになる。
// - 旗 STOP だけを持つスコープ（REPEATABLE）。
//
//===----------------------------------------------------------------------===//

#include "NOSException.h"
#include "common/nos.h"
#include "llvm/CodeGen/AsmPrinter.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/CodeGen/TargetSubtargetInfo.h"
#include "llvm/IR/Function.h"
#include "llvm/MC/MCAsmInfo.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCObjectFileInfo.h"
#include "llvm/MC/MCSectionNOS.h"
#include "llvm/MC/MCStreamer.h"

using namespace llvm;

NOSException::NOSException(AsmPrinter *A) : EHStreamer(A) {}

NOSException::~NOSException() = default;

/// First から区画の終わりまでの基本ブロックが、戻ってくる呼び出しを持つか。
static bool sectionHasCalls(const MachineBasicBlock &First) {
  for (const MachineBasicBlock &MBB :
       make_range(First.getIterator(), First.getParent()->end())) {
    if (any_of(MBB, [](const MachineInstr &MI) {
          return MI.isCall() && !MI.isReturn();
        }))
      return true;
    if (MBB.isEndSection())
      break;
  }
  return false;
}

/// S のイメージの先頭からの位置（IMAGE64）。S が無ければ 0。
static void emitImageOffset(AsmPrinter &Asm, const MCSymbol *S) {
  MCStreamer &OS = *Asm.OutStreamer;
  if (!S) {
    OS.emitInt64(0);
    return;
  }
  auto Spec = Asm.MAI.getSpecifierForName("NOS_IMAGE");
  assert(Spec && "対象の MCAsmInfo が NOS_IMAGE を持たない");
  OS.emitValue(MCSymbolRefExpr::create(S, *Spec, Asm.OutContext), 8);
}

/// struct nos_unwind_scope。
static void emitScope(AsmPrinter &Asm, uint64_t Flags, const MCSymbol *Matcher,
                      const MCSymbol *Sites, uint64_t SiteCount,
                      const MCSymbol *Clauses, uint64_t ClauseCount) {
  MCStreamer &OS = *Asm.OutStreamer;
  OS.AddComment("bytes");
  OS.emitInt64(sizeof(nos_unwind_scope));
  OS.AddComment("flags");
  OS.emitInt64(Flags);
  OS.AddComment("matcher");
  emitImageOffset(Asm, Matcher);
  OS.AddComment("sites");
  emitImageOffset(Asm, Sites);
  OS.AddComment("site_count");
  OS.emitInt64(SiteCount);
  OS.AddComment("site_bytes");
  OS.emitInt64(sizeof(nos_unwind_site));
  OS.AddComment("clauses");
  emitImageOffset(Asm, Clauses);
  OS.AddComment("clause_count");
  OS.emitInt64(ClauseCount);
  OS.AddComment("clause_bytes");
  OS.emitInt64(sizeof(nos_unwind_clause));
}

void NOSException::beginFunction(const MachineFunction *MF) {
  // 巻き戻しが通りうる関数（--unwind=yes の uwtable、例外を出しうる、型を照らす
  // 関数を持つ）のうち、呼び出しを持つ物が記録を持つ。呼び出しを持たない関数は
  // 巻き戻しの途中のフレームにならず、例外を使わずに組んだコード（--unwind=no、
  // kernel、uefi）は記録を持たない（docs/nocturne-native-abi.md の §0）。
  Active = MF->getFunction().needsUnwindTableEntry() &&
           MF->getFrameInfo().hasCalls();
  Fragments.clear();
}

void NOSException::beginBasicBlockSection(const MachineBasicBlock &MBB) {
  if (!Active)
    return;
  MCSymbol *Begin = Asm->createTempSymbol("nos_unwind_begin");
  Asm->OutStreamer->emitLabel(Begin);
  Fragments.push_back({Asm->OutStreamer->getCurrentSectionOnly(), Begin,
                       nullptr, sectionHasCalls(MBB)});
}

void NOSException::endBasicBlockSection(const MachineBasicBlock &MBB) {
  if (!Active || Fragments.empty())
    return;
  Fragments.back().End = Asm->createTempSymbol("nos_unwind_end");
  Asm->OutStreamer->emitLabel(Fragments.back().End);
}

MCSymbol *NOSException::wordFor(const GlobalValue *GV) {
  auto [It, Inserted] = Words.try_emplace(GV, nullptr);
  if (Inserted)
    It->second =
        GV->hasLocalLinkage()
            ? Asm->createTempSymbol("nos_unwind_word")
            : Asm->OutContext.getOrCreateSymbol(Twine("nos.unwind.word.") +
                                                Asm->getSymbol(GV)->getName());
  return It->second;
}

MCSymbol *NOSException::stopScope() {
  if (!StopScope)
    StopScope = Asm->OutContext.getOrCreateSymbol("nos.unwind.scope.stop");
  return StopScope;
}

void NOSException::endModule() {
  MCStreamer &OS = *Asm->OutStreamer;
  MCContext &Ctx = Asm->OutContext;
  for (const auto &[GV, Word] : Words) {
    MCSymbol *Target = Asm->getSymbol(GV);
    bool Repeatable = !GV->hasLocalLinkage();
    OS.switchSection(Ctx.getNOSSection(
        Twine("nos.constant.bound.unwind.") + Target->getName(),
        NOS_CHUNK_CONSTANT));
    OS.emitValueToAlignment(Align(8));
    if (Repeatable)
      OS.emitNOSRepeatable(Word);
    OS.emitLabel(Word);
    OS.emitValue(MCSymbolRefExpr::create(Target, Ctx), 8);
  }
  Words.clear();

  if (StopScope) {
    OS.switchSection(
        Ctx.getNOSSection("nos.constant.unwind.stop", NOS_CHUNK_CONSTANT));
    OS.emitValueToAlignment(Align(8));
    OS.emitNOSRepeatable(StopScope);
    OS.emitLabel(StopScope);
    emitScope(*Asm, NOS_UNWIND_SCOPE_STOP, nullptr, nullptr, 0, nullptr, 0);
    StopScope = nullptr;
  }
}

void NOSException::emitScopes(const MachineFunction &MF, bool Stop,
                              SmallVectorImpl<MCSymbol *> &Scopes) {
  MCContext &Ctx = Asm->OutContext;
  // 着地の基本ブロックが消えた物は数えない。
  SmallVector<const LandingPadInfo *, 16> LandingPads;
  for (const LandingPadInfo &LPI : MF.getLandingPads())
    if (!LPI.LandingPadLabel || LPI.LandingPadLabel->isDefined())
      LandingPads.push_back(&LPI);

  // 場所を持たない塊：STOP の関数は旗だけのスコープを共有し、ほかの関数は
  // スコープを持たない。
  MCSymbol *Empty = Stop ? stopScope() : nullptr;
  Scopes.assign(Fragments.size(), Empty);
  if (LandingPads.empty())
    return;

  // 節の並び（関数で一つ）。着地ごとに、照らす順に続く範囲を持ち、同じ範囲は
  // 共有する。LandingPadInfo::TypeIds は照らす順の逆で、0 は片付けである。
  struct Clause {
    uint64_t Kind;
    uint64_t Selector;
    const GlobalValue *Type;
    bool operator==(const Clause &O) const {
      return Kind == O.Kind && Selector == O.Selector && Type == O.Type;
    }
  };
  struct Slice {
    uint64_t First;
    uint64_t Count;
  };
  const std::vector<const GlobalValue *> &TypeInfos = MF.getTypeInfos();
  SmallVector<Clause, 16> Clauses;
  SmallVector<Slice, 16> Slices;
  // 着地ごとの Slices の添字に 1 を足した物（0 は節を持たない片付け）。
  SmallVector<unsigned, 16> SliceIDs;
  bool HasTypedCatch = false;
  for (const LandingPadInfo *LP : LandingPads) {
    SmallVector<Clause, 8> Cur;
    for (int TypeID : reverse(LP->TypeIds)) {
      if (TypeID < 0) {
        Ctx.reportError(SMLoc(), "関数 " + MF.getName() +
                                     "：投げてよい型の並び（landingpad の "
                                     "filter）は、Nocturne のスコープの表"
                                     "（§0）に無い");
        return;
      }
      if (TypeID == 0) {
        Cur.push_back({NOS_UNWIND_CLAUSE_CLEANUP, 0, nullptr});
        continue;
      }
      assert(unsigned(TypeID) <= TypeInfos.size() && "型の番号が型の並びの外");
      const GlobalValue *Type = TypeInfos[TypeID - 1];
      Cur.push_back({Type ? uint64_t(NOS_UNWIND_CLAUSE_CATCH)
                          : uint64_t(NOS_UNWIND_CLAUSE_CATCH_ALL),
                     uint64_t(TypeID), Type});
      HasTypedCatch |= Type != nullptr;
    }
    if (Cur.empty()) {
      SliceIDs.push_back(0);
      continue;
    }
    auto Same = find_if(Slices, [&](const Slice &S) {
      return ArrayRef(Clauses).slice(S.First, S.Count) == ArrayRef(Cur);
    });
    if (Same == Slices.end()) {
      Slices.push_back({Clauses.size(), Cur.size()});
      Clauses.append(Cur.begin(), Cur.end());
      Same = std::prev(Slices.end());
    }
    SliceIDs.push_back(unsigned(Same - Slices.begin()) + 1);
  }

  SmallVector<CallSiteEntry, 64> CallSites;
  SmallVector<CallSiteRange, 4> CallSiteRanges;
  computeCallSiteTable(CallSites, CallSiteRanges, LandingPads, SliceIDs);
  if (CallSiteRanges.size() != Fragments.size()) {
    Ctx.reportError(SMLoc(), "関数 " + MF.getName() +
                                 "：呼び出しの場所の範囲の数が、関数の塊の数と"
                                 "違う");
    return;
  }

  // 型を捕まえる節があれば、言語のランタイムの型を照らす関数（personality）。
  MCSymbol *Matcher = nullptr;
  if (HasTypedCatch) {
    const Function &F = MF.getFunction();
    const auto *MatcherGV =
        F.hasPersonalityFn()
            ? dyn_cast<GlobalValue>(F.getPersonalityFn()->stripPointerCasts())
            : nullptr;
    if (!MatcherGV) {
      Ctx.reportError(SMLoc(), "関数 " + MF.getName() +
                                   "：型を捕まえる節があるのに、型を照らす"
                                   "関数（personality）が無い");
      return;
    }
    Matcher = wordFor(MatcherGV);
  }

  MCStreamer &OS = *Asm->OutStreamer;
  MCSymbol *ClausesSym =
      Clauses.empty() ? nullptr : Asm->createTempSymbol("nos_unwind_clauses");
  bool Emitted = false;
  for (auto [K, Range] : enumerate(CallSiteRanges)) {
    const Fragment &Frag = Fragments[K];
    if (!Frag.HasCalls)
      continue;
    // STOP の関数では、着地の無い場所は「ここで終わる」と同じなので書かない。
    SmallVector<const CallSiteEntry *, 16> Sites;
    for (const CallSiteEntry &S : ArrayRef(CallSites).slice(
             Range.CallSiteBeginIdx,
             Range.CallSiteEndIdx - Range.CallSiteBeginIdx))
      if (S.LPad || !Stop)
        Sites.push_back(&S);
    if (Sites.empty())
      continue;

    if (!Emitted) {
      OS.switchSection(
          Ctx.getObjectFileInfo()->getNOSChildSection(
              *Fragments.front().Section, "nos.constant.unwind",
              NOS_CHUNK_CONSTANT));
      OS.emitValueToAlignment(Align(8));
      Emitted = true;
    }
    MCSymbol *ScopeSym = Asm->createTempSymbol("nos_unwind_scope");
    MCSymbol *SitesSym = Asm->createTempSymbol("nos_unwind_sites");
    Scopes[K] = ScopeSym;
    OS.emitLabel(ScopeSym);
    emitScope(*Asm, Stop ? NOS_UNWIND_SCOPE_STOP : 0, Matcher, SitesSym,
              Sites.size(), ClausesSym, Clauses.size());

    OS.emitLabel(SitesSym);
    for (const CallSiteEntry *S : Sites) {
      // 印の無い端は、塊の端である。
      MCSymbol *Begin = S->BeginLabel ? S->BeginLabel : Frag.Begin;
      MCSymbol *End = S->EndLabel ? S->EndLabel : Frag.End;
      Slice Picked = {0, 0};
      if (S->LPad && S->Action)
        Picked = Slices[S->Action - 1];
      // struct nos_unwind_site
      OS.AddComment("start");
      emitImageOffset(*Asm, Begin);
      OS.AddComment("length");
      Asm->emitLabelDifference(End, Begin, 8);
      OS.AddComment("landing");
      emitImageOffset(*Asm, S->LPad ? S->LPad->LandingPadLabel : nullptr);
      OS.AddComment("clause_first");
      OS.emitInt64(Picked.First);
      OS.AddComment("clause_count");
      OS.emitInt64(Picked.Count);
    }
  }

  if (!Emitted || !ClausesSym)
    return;
  OS.emitLabel(ClausesSym);
  for (const Clause &C : Clauses) {
    // struct nos_unwind_clause
    OS.AddComment("kind");
    OS.emitInt64(C.Kind);
    OS.AddComment("selector");
    OS.emitInt64(C.Selector);
    OS.AddComment("type");
    emitImageOffset(*Asm, C.Type ? wordFor(C.Type) : nullptr);
  }
}

void NOSException::emitRecords(
    const MachineFunction &MF,
    const TargetFrameLowering::NOSUnwindFrame &Frame,
    ArrayRef<MCSymbol *> Scopes) {
  MCStreamer &OS = *Asm->OutStreamer;
  MCContext &Ctx = Asm->OutContext;
  if (Frame.Offset & ~NOS_UNWIND_FRAME_OFFSET) {
    Ctx.reportError(SMLoc(), "関数 " + MF.getName() + "：F の基準からの差 " +
                                 Twine(Frame.Offset) +
                                 " が、8 の倍数の足す数でない");
    return;
  }
  uint64_t FrameWord =
      (Frame.FramePointer ? NOS_UNWIND_FRAME_POINTER : 0) | Frame.Offset;
  for (auto [Frag, Scope] : zip_equal(Fragments, Scopes)) {
    if (!Frag.HasCalls)
      continue;
    OS.switchSection(Ctx.getObjectFileInfo()->getNOSChildSection(
        *Frag.Section, "nos.unwind", NOS_CHUNK_UNWIND,
        sizeof(nos_obj_unwind) + Frame.Saved.size() * sizeof(uint64_t)));
    OS.emitValueToAlignment(Align(8));
    // struct nos_obj_unwind と、保たれるレジスターの語
    OS.AddComment("start");
    emitImageOffset(*Asm, Frag.Begin);
    OS.AddComment("length");
    Asm->emitLabelDifference(Frag.End, Frag.Begin, 8);
    OS.AddComment("scope");
    emitImageOffset(*Asm, Scope);
    OS.AddComment(Twine("frame: ") + (Frame.FramePointer ? "fp" : "sp") +
                  " + " + Twine(Frame.Offset));
    OS.emitInt64(FrameWord);
    for (auto [I, N] : enumerate(Frame.Saved)) {
      OS.AddComment("saved[" + Twine(I) + "]");
      OS.emitInt64(N);
    }
  }
}

void NOSException::endFunction(const MachineFunction *MF) {
  if (!Active)
    return;
  Active = false;
  // 呼び出しを持たない関数は、巻き戻しの途中のフレームにならない（§0）。
  if (none_of(Fragments, [](const Fragment &F) { return F.HasCalls; }))
    return;
  Expected<TargetFrameLowering::NOSUnwindFrame> Frame =
      MF->getSubtarget().getFrameLowering()->getNOSUnwindFrame(*MF);
  if (!Frame) {
    Asm->OutContext.reportError(
        SMLoc(), "関数 " + MF->getName() +
                     " の呼び出しの所のフレームを、Nocturne の巻き戻しの記録"
                     "（§0）で書けない：" +
                     toString(Frame.takeError()));
    return;
  }
  // 例外を出さない関数（C++ の noexcept）は、探す段をここで終える（§0 の
  // 旗 STOP）。
  SmallVector<MCSymbol *, 4> Scopes;
  emitScopes(*MF, MF->getFunction().doesNotThrow(), Scopes);
  emitRecords(*MF, *Frame, Scopes);
}
