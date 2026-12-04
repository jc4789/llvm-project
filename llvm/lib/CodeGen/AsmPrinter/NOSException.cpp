//===- NOSException.cpp - Nocturne の巻き戻しの表 -------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 出す物（docs/nos.md §3.8, §5.1、docs/nocturne-native-abi.md §0、
// llvm/BinaryFormat/nos.h）：
// - 記録 struct nos_obj_unwind（80 byte）：関数の塊に紐づく NOS_CHUNK_UNWIND
//   の塊 nos.unwind<接尾辞>。start と scope は NOS_RELOC_IMAGE64
//   （.quad sym@NOS_IMAGE）。リンカーが (frame, saved[6]) を重複排除して
//   NOS_TABLE_UNWIND（32 byte）と NOS_TABLE_UNWIND_DESCS（56 byte）へ分ける。
// - スコープ表（CONSTANT 領域）：同じ親の NOS_CHUNK_CONSTANT の塊
//   nos.constant.unwind<接尾辞>。関数の部分（塊）ごとに
//   struct nos_unwind_scope（40 byte）と struct nos_unwind_site[]（40 byte）
//   を置き、平坦な struct nos_unwind_clause[]（24 byte）は関数で一つ。
//   CATCH 節の type_offset は CONSTANT 内の RTTI シンボルを IMAGE64 で直接指す。
// - 型照合関数スロット（BOUND 領域）：型捕捉（NOS_UNWIND_CLAUSE_CATCH）がある
//   ときだけ、personality 関数ごとに REPEATABLE な 8 byte スロット 1 語を
//   endModule() で出力する（イメージ全体で 1 語に重複排除される）。
//
//===----------------------------------------------------------------------===//

#include "NOSException.h"
#include "common/nos.h"
#include "llvm/CodeGen/AsmPrinter.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/IR/Function.h"
#include "llvm/MC/MCAsmInfo.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCDwarf.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCObjectFileInfo.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCSectionNOS.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSymbolNOS.h"
#include "llvm/Support/LEB128.h"

using namespace llvm;

NOSException::NOSException(AsmPrinter *A) : EHStreamer(A) {
  // 記録の saved の順（§0）：rbx、rbp、r12、r13、r14、r15。.NOS のマシンは
  // x86-64 だけ。
  const MCRegisterInfo &MRI = *Asm->OutContext.getRegisterInfo();
  static constexpr StringLiteral SavedNames[6] = {"RBX", "RBP", "R12",
                                                  "R13", "R14", "R15"};
  bool Found[9] = {};
  for (unsigned Reg = 1, E = MRI.getNumRegs(); Reg != E; ++Reg) {
    StringRef Name = MRI.getName(Reg);
    auto Dwarf = [&] { return unsigned(MRI.getDwarfRegNum(Reg, true)); };
    for (unsigned I = 0; I != 6; ++I)
      if (Name == SavedNames[I]) {
        DwarfSaved[I] = Dwarf();
        Found[I] = true;
      }
    if (Name == "RSP") {
      DwarfRSP = Dwarf();
      Found[6] = true;
    } else if (Name == "RBP") {
      DwarfRBP = Dwarf();
      Found[7] = true;
    } else if (Name == "RIP") {
      DwarfRIP = Dwarf();
      Found[8] = true;
    }
  }
  if (!llvm::all_of(Found, [](bool B) { return B; }))
    report_fatal_error("Nocturne の巻き戻しの記録は x86-64 のレジスターで書く");
}

NOSException::~NOSException() = default;

int NOSException::savedIndex(unsigned DwarfRegister) const {
  for (unsigned I = 0; I != 6; ++I)
    if (DwarfSaved[I] == DwarfRegister)
      return I;
  return -1;
}

void NOSException::beginFunction(const MachineFunction *MF) {
  // 巻き戻しが通りうる関数（uwtable、例外を出しうる、personality を持つ）
  // だけが記録を持つ。この時、フレームの組み立ては CFI の命令を出す
  // （MachineFunction::needsFrameMoves）。
  Active = MF->getFunction().needsUnwindTableEntry();
  // 関数の入口：CFA は rsp + 8、戻りのアドレスは [CFA - 8]。
  Current = Row();
  Current.CfaRegister = DwarfRSP;
  Current.CfaOffset = 8;
  Remembered.clear();
  Fragments.clear();
  Reported = false;
}

void NOSException::beginBasicBlockSection(const MachineBasicBlock &MBB) {
  if (!Active)
    return;
  MCSymbol *Begin = Asm->createTempSymbol("nos_unwind_begin");
  Asm->OutStreamer->emitLabel(Begin);
  Fragment F;
  F.Section = Asm->OutStreamer->getCurrentSectionOnly();
  F.Begin = Begin;
  F.RangeBegin = Begin;
  Fragments.push_back(F);
}

void NOSException::endBasicBlockSection(const MachineBasicBlock &MBB) {
  if (!Active || Fragments.empty())
    return;
  Fragment &F = Fragments.back();
  F.End = Asm->createTempSymbol("nos_unwind_end");
  Asm->OutStreamer->emitLabel(F.End);
  if (F.HaveState)
    F.Ranges.push_back({F.RangeBegin, F.End, F.State});
}

void NOSException::unsupported(const Twine &Why) {
  if (Reported)
    return;
  Reported = true;
  Asm->OutContext.reportError(
      SMLoc(), "関数 " + Asm->MF->getName() +
                   " の呼び出しの所のフレームを、Nocturne の巻き戻しの記録"
                   "（§0）で書けない：" +
                   Why);
}

void NOSException::frameInstruction(const MCCFIInstruction &Inst) {
  if (!Active)
    return;
  Row &R = Current;
  auto Saved = [&](unsigned Reg) { return savedIndex(Reg); };
  // 記録が書けるのは、§0 の保たれる 6 個のレジスターの保存だけである。ほかの
  // レジスターの保存を黙って捨てると、巻き戻した先でその値が壊れる。
  auto Foreign = [&](uint64_t Reg) {
    if (Reg == DwarfRSP)
      return;
    unsupported("rbx、rbp、r12〜r15 のほかのレジスター（DWARF の " +
                Twine(Reg) + " 番）を保存する");
  };
  switch (Inst.getOperation()) {
  case MCCFIInstruction::OpSameValue:
  case MCCFIInstruction::OpRestore: {
    unsigned Reg = Inst.getRegister();
    if (int I = Saved(Reg); I >= 0) {
      R.Saved[I] = 0;
      R.SavedKnown[I] = true;
    } else if (Reg == DwarfRIP) {
      R.ReturnKnown = Inst.getOperation() == MCCFIInstruction::OpRestore;
    }
    return;
  }
  case MCCFIInstruction::OpRememberState:
    Remembered.push_back(R);
    return;
  case MCCFIInstruction::OpRestoreState:
    if (Remembered.empty()) {
      R.CfaKnown = false;
      return;
    }
    R = Remembered.pop_back_val();
    return;
  case MCCFIInstruction::OpOffset:
  case MCCFIInstruction::OpRelOffset: {
    unsigned Reg = Inst.getRegister();
    // rel_offset は CFA の基準のレジスターからの差。
    int64_t Offset = Inst.getOffset();
    if (Inst.getOperation() == MCCFIInstruction::OpRelOffset)
      Offset -= R.CfaOffset;
    if (int I = Saved(Reg); I >= 0) {
      R.Saved[I] = Offset;
      R.SavedKnown[I] = true;
    } else if (Reg == DwarfRIP) {
      R.ReturnKnown = Offset == -8;
    } else {
      Foreign(Reg);
    }
    return;
  }
  case MCCFIInstruction::OpDefCfaRegister:
    R.CfaRegister = Inst.getRegister();
    return;
  case MCCFIInstruction::OpDefCfaOffset:
    R.CfaOffset = Inst.getOffset();
    return;
  case MCCFIInstruction::OpDefCfa:
    R.CfaRegister = Inst.getRegister();
    R.CfaOffset = Inst.getOffset();
    R.CfaKnown = true;
    return;
  case MCCFIInstruction::OpAdjustCfaOffset:
    R.CfaOffset += Inst.getOffset();
    return;
  case MCCFIInstruction::OpUndefined:
  case MCCFIInstruction::OpRegister:
  case MCCFIInstruction::OpValOffset: {
    unsigned Reg = Inst.getRegister();
    if (int I = Saved(Reg); I >= 0)
      R.SavedKnown[I] = false;
    else if (Reg == DwarfRIP)
      R.ReturnKnown = false;
    else if (Inst.getOperation() != MCCFIInstruction::OpUndefined)
      Foreign(Reg);
    return;
  }
  case MCCFIInstruction::OpEscape: {
    // DW_CFA_def_cfa_expression は CFA を、DW_CFA_expression と
    // DW_CFA_val_expression は一つのレジスターを、記録で書けない規則にする。
    // ほかの中身は分からないので、全部を書けないものにする。
    StringRef Bytes = Inst.getValues();
    uint8_t Op = Bytes.empty() ? 0 : uint8_t(Bytes[0]);
    if (Op == dwarf::DW_CFA_def_cfa_expression) {
      R.CfaKnown = false;
      return;
    }
    if (Op == dwarf::DW_CFA_expression || Op == dwarf::DW_CFA_val_expression) {
      unsigned Size = 0;
      const char *Error = nullptr;
      uint64_t Reg = decodeULEB128(Bytes.bytes_begin() + 1, &Size,
                                   Bytes.bytes_end(), &Error);
      if (!Error) {
        if (int I = Saved(Reg); I >= 0)
          R.SavedKnown[I] = false;
        else if (Reg == DwarfRIP)
          R.ReturnKnown = false;
        else
          Foreign(Reg);
        return;
      }
    }
    R.CfaKnown = false;
    R.ReturnKnown = false;
    R.SavedKnown.fill(false);
    return;
  }
  case MCCFIInstruction::OpGnuArgsSize:
  case MCCFIInstruction::OpLabel:
    return;
  case MCCFIInstruction::OpLLVMDefAspaceCfa:
  case MCCFIInstruction::OpWindowSave:
  case MCCFIInstruction::OpNegateRAState:
  case MCCFIInstruction::OpNegateRAStateWithPC:
  case MCCFIInstruction::OpLLVMRegisterPair:
  case MCCFIInstruction::OpLLVMVectorRegisters:
  case MCCFIInstruction::OpLLVMVectorOffset:
  case MCCFIInstruction::OpLLVMVectorRegisterMask:
    R.CfaKnown = false;
    return;
  }
}

std::string NOSException::frameAt(Frame &F) const {
  const Row &R = Current;
  if (!R.CfaKnown)
    return "F（CFA）が式で決まる";
  if (!R.ReturnKnown)
    return "戻りのアドレスが [F - 8] にない";
  if (R.CfaRegister == DwarfRSP)
    F.Base = 0;
  else if (R.CfaRegister == DwarfRBP)
    F.Base = NOS_UNWIND_FRAME_POINTER;
  else
    return "F（CFA）の基準のレジスターが rsp でも rbp でもない";
  if (R.CfaOffset < 0 || R.CfaOffset % 8)
    return "F の基準のレジスターからの差（" + std::to_string(R.CfaOffset) +
           "）が 0 以上の 8 の倍数でない";
  F.Offset = uint64_t(R.CfaOffset);
  static constexpr const char *Names[6] = {"rbx", "rbp", "r12",
                                           "r13", "r14", "r15"};
  for (unsigned I = 0; I != 6; ++I) {
    if (!R.SavedKnown[I])
      return std::string(Names[I]) + " の保存の場所が F からの差で書けない";
    int64_t Offset = R.Saved[I];
    if (!Offset) {
      F.Saved[I] = 0;
      continue;
    }
    if (Offset > -16 || Offset % 8)
      return std::string(Names[I]) + " の保存の場所（F" +
             std::to_string(Offset) + "）が [F - 8n]（n ≥ 2）でない";
    F.Saved[I] = uint64_t(-Offset / 8);
  }
  return {};
}

void NOSException::beginCall(const MachineInstr &MI) {
  if (!Active || Fragments.empty())
    return;
  Frame State;
  std::string Why = frameAt(State);
  if (!Why.empty()) {
    unsupported(Why);
    return;
  }
  Fragment &F = Fragments.back();
  if (!F.HaveState) {
    F.State = State;
    F.HaveState = true;
    return;
  }
  if (State == F.State)
    return;
  // 呼び出しの所の状態が変わった：前の範囲をこの呼び出しの前で閉じる。
  // 引く値は戻りのアドレス − 1 で、呼び出しの命令の中を指すので、この
  // 呼び出しは新しい範囲に入る。
  MCSymbol *Split = Asm->createTempSymbol("nos_unwind_split");
  Asm->OutStreamer->emitLabel(Split);
  F.Ranges.push_back({F.RangeBegin, Split, F.State});
  F.RangeBegin = Split;
  F.State = State;
}

/// 64 bit のイメージのベースからのオフセット（S@NOS_IMAGE。IMAGE64）。
/// S が無ければ 0。
static void emitImageOffset(AsmPrinter &Asm, const MCSymbol *S) {
  MCStreamer &OS = *Asm.OutStreamer;
  if (!S) {
    OS.emitInt64(0);
    return;
  }
  auto Spec = Asm.MAI.getSpecifierForName("NOS_IMAGE");
  assert(Spec && "target MCAsmInfo must register NOS_IMAGE specifier");
  OS.emitValue(MCSymbolRefExpr::create(S, *Spec, Asm.OutContext), 8);
}

MCSymbol *NOSException::getOrCreateMatcherSlot(const GlobalValue *MatcherGV) {
  auto It = MatcherSlotMap.find(MatcherGV);
  if (It != MatcherSlotMap.end())
    return It->second;
  MCSymbol *MatcherSym = Asm->getSymbol(MatcherGV);
  MCSymbol *SlotSym = Asm->OutContext.getOrCreateSymbol(
      Twine("__nos_unwind_matcher.") + MatcherSym->getName());
  MatcherSlotMap.try_emplace(MatcherGV, SlotSym);
  MatcherSlots.push_back({MatcherGV, SlotSym});
  return SlotSym;
}

void NOSException::endModule() {
  if (MatcherSlots.empty())
    return;
  MCStreamer &OS = *Asm->OutStreamer;
  MCContext &Ctx = Asm->OutContext;
  for (const auto &[MatcherGV, SlotSym] : MatcherSlots) {
    MCSymbol *MatcherSym = Asm->getSymbol(MatcherGV);
    // REPEATABLE な 1 語 BOUND スロット（イメージ全体で 1 語に重複排除）。
    MCSection *SlotSec = Ctx.getNOSSection(
        Twine("nos.constant.bound.matcher.") + MatcherSym->getName(),
        NOS_CHUNK_CONSTANT, /*ChunkFlags=*/0, /*AttachedName=*/"",
        static_cast<const MCSymbolNOS *>(SlotSym));
    OS.switchSection(SlotSec);
    OS.emitValueToAlignment(Align(8));
    OS.emitNOSRepeatable(SlotSym);
    OS.emitLabel(SlotSym);
    OS.AddComment("型照合関数スロット");
    OS.emitValue(MCSymbolRefExpr::create(MatcherSym, Ctx), 8);
  }
  MatcherSlots.clear();
  MatcherSlotMap.clear();
}

void NOSException::emitScopeTables(SmallVectorImpl<MCSymbol *> &Scopes) {
  const MachineFunction &MF = *Asm->MF;
  const std::vector<const GlobalValue *> &TypeInfos = MF.getTypeInfos();
  MCStreamer &OS = *Asm->OutStreamer;
  MCContext &Ctx = Asm->OutContext;
  const MCObjectFileInfo &OFI = *Ctx.getObjectFileInfo();

  SmallVector<const LandingPadInfo *, 16> LandingPads;
  for (const LandingPadInfo &LPI : MF.getLandingPads()) {
    // 着地の場所の基本ブロックが消えたものは数えない。
    if (LPI.LandingPadLabel && !LPI.LandingPadLabel->isDefined())
      continue;
    LandingPads.push_back(&LPI);
  }

  // 平坦な nos_unwind_clause 配列を構築する。
  // LandingPadInfo::TypeIds は評価順の逆順（片付けがあれば先頭が 0）なので、
  // 逆走査して評価順の連続スライスを作る。同一スライスは共有する。
  struct ClauseRecord {
    uint64_t Kind;
    uint64_t Selector;
    const GlobalValue *TypeGV;
    bool operator==(const ClauseRecord &O) const {
      return Kind == O.Kind && Selector == O.Selector && TypeGV == O.TypeGV;
    }
  };
  struct ClauseSlice {
    uint64_t First = 0;
    uint64_t Count = 0;
  };

  SmallVector<ClauseRecord, 16> Clauses;
  SmallVector<ClauseSlice, 16> Slices;
  SmallVector<unsigned, 16> SliceIDs;
  SliceIDs.reserve(LandingPads.size());
  bool HasTypedCatch = false;

  for (const LandingPadInfo *LP : LandingPads) {
    if (LP->TypeIds.empty()) {
      // landing != 0 かつ clause_count == 0 は片付けのみ。
      SliceIDs.push_back(0);
      continue;
    }
    SmallVector<ClauseRecord, 8> Cur;
    Cur.reserve(LP->TypeIds.size());
    for (auto It = LP->TypeIds.rbegin(), E = LP->TypeIds.rend(); It != E;
         ++It) {
      int TypeID = *It;
      if (TypeID < 0) {
        Ctx.reportError(SMLoc(),
                        "関数 " + MF.getName() +
                            "：投げてよい型の並び（landingpad の filter）は "
                            "Nocturne の巻き戻し表（§0）に無い");
        return;
      }
      if (TypeID == 0) {
        Cur.push_back({NOS_UNWIND_CLAUSE_CLEANUP, 0, nullptr});
      } else {
        size_t Idx = static_cast<size_t>(TypeID - 1);
        const GlobalValue *TypeGV =
            Idx < TypeInfos.size() ? TypeInfos[Idx] : nullptr;
        if (!TypeGV) {
          Cur.push_back(
              {NOS_UNWIND_CLAUSE_CATCH_ALL, static_cast<uint64_t>(TypeID),
               nullptr});
        } else {
          Cur.push_back(
              {NOS_UNWIND_CLAUSE_CATCH, static_cast<uint64_t>(TypeID), TypeGV});
          HasTypedCatch = true;
        }
      }
    }

    // 既出の同一連続スライスを再利用する。
    unsigned FoundID = 0;
    for (size_t SIdx = 0; SIdx != Slices.size(); ++SIdx) {
      const ClauseSlice &S = Slices[SIdx];
      if (S.Count != Cur.size())
        continue;
      bool Same = true;
      for (uint64_t K = 0; K != S.Count; ++K) {
        if (!(Clauses[S.First + K] == Cur[K])) {
          Same = false;
          break;
        }
      }
      if (Same) {
        FoundID = static_cast<unsigned>(SIdx + 1);
        break;
      }
    }
    if (!FoundID) {
      ClauseSlice NewSlice{Clauses.size(), Cur.size()};
      Clauses.append(Cur.begin(), Cur.end());
      Slices.push_back(NewSlice);
      FoundID = static_cast<unsigned>(Slices.size());
    }
    SliceIDs.push_back(FoundID);
  }

  SmallVector<CallSiteEntry, 64> CallSites;
  SmallVector<CallSiteRange, 4> CallSiteRanges;
  computeCallSiteTable(CallSites, CallSiteRanges, LandingPads, SliceIDs);
  if (CallSiteRanges.size() != Fragments.size()) {
    Ctx.reportError(SMLoc(), "関数 " + MF.getName() +
                                 "：呼び出しの場所の表の部分の数が、関数の"
                                 "セクションの部分の数と違う");
    return;
  }

  // 型捕捉（NOS_UNWIND_CLAUSE_CATCH）があるときだけ、イメージ共有の 1 語
  // BOUND 型照合関数スロットを参照する。片付けと catch (...) のみなら 0。
  MCSymbol *MatcherSlot = nullptr;
  if (HasTypedCatch) {
    const Function &F = MF.getFunction();
    const auto *Matcher =
        F.hasPersonalityFn()
            ? dyn_cast<GlobalValue>(F.getPersonalityFn()->stripPointerCasts())
            : nullptr;
    if (!Matcher) {
      Ctx.reportError(SMLoc(), "関数 " + MF.getName() +
                                   "：型を見る捕捉があるのに、型を照らす"
                                   "関数（personality）が無い");
      return;
    }
    MatcherSlot = getOrCreateMatcherSlot(Matcher);
  }

  // スコープ表・サイト配列・節配列をすべて CONSTANT 領域へ出力する。
  MCSection &Main = *Fragments.front().Section;
  OS.switchSection(
      OFI.getNOSChildSection(Main, "nos.constant.unwind", NOS_CHUNK_CONSTANT));
  OS.emitValueToAlignment(Align(8));

  MCSymbol *ClausesSym =
      Clauses.empty() ? nullptr : Asm->createTempSymbol("nos_clauses");

  for (const CallSiteRange &Range : CallSiteRanges) {
    MCSymbol *ScopeSym = Asm->createTempSymbol("nos_scope");
    Scopes.push_back(ScopeSym);
    size_t SiteCount = Range.CallSiteEndIdx - Range.CallSiteBeginIdx;
    MCSymbol *SitesSym =
        SiteCount ? Asm->createTempSymbol("nos_sites") : nullptr;

    // struct nos_unwind_scope（40 byte）
    OS.emitLabel(ScopeSym);
    OS.AddComment("matcher");
    emitImageOffset(*Asm, MatcherSlot);
    OS.AddComment("sites");
    emitImageOffset(*Asm, SitesSym);
    OS.AddComment("site_count");
    OS.emitInt64(SiteCount);
    OS.AddComment("clauses");
    emitImageOffset(*Asm, ClausesSym);
    OS.AddComment("clause_count");
    OS.emitInt64(Clauses.size());

    if (!SitesSym)
      continue;
    OS.emitLabel(SitesSym);
    for (size_t I = Range.CallSiteBeginIdx; I != Range.CallSiteEndIdx; ++I) {
      const CallSiteEntry &S = CallSites[I];
      MCSymbol *Begin = S.BeginLabel ? S.BeginLabel : Range.FragmentBeginLabel;
      MCSymbol *End = S.EndLabel ? S.EndLabel : Range.FragmentEndLabel;
      uint64_t ClauseFirst = 0;
      uint64_t ClauseCount = 0;
      if (S.LPad && S.Action != 0) {
        const ClauseSlice &Slice = Slices[S.Action - 1];
        ClauseFirst = Slice.First;
        ClauseCount = Slice.Count;
      }

      // struct nos_unwind_site（40 byte）
      OS.AddComment("start");
      emitImageOffset(*Asm, Begin);
      OS.AddComment("length");
      Asm->emitLabelDifference(End, Begin, 8);
      OS.AddComment("landing");
      emitImageOffset(*Asm, S.LPad ? S.LPad->LandingPadLabel : nullptr);
      OS.AddComment("clause_first");
      OS.emitInt64(ClauseFirst);
      OS.AddComment("clause_count");
      OS.emitInt64(ClauseCount);
    }
  }

  if (ClausesSym) {
    OS.emitLabel(ClausesSym);
    for (const ClauseRecord &C : Clauses) {
      // struct nos_unwind_clause（24 byte）
      OS.AddComment("kind");
      OS.emitInt64(C.Kind);
      OS.AddComment("selector");
      OS.emitInt64(C.Selector);
      OS.AddComment("type_offset");
      if (C.Kind == NOS_UNWIND_CLAUSE_CATCH)
        emitImageOffset(*Asm, Asm->getSymbol(C.TypeGV));
      else
        OS.emitInt64(0);
    }
  }
}

void NOSException::emitRecords(ArrayRef<MCSymbol *> Scopes) {
  MCStreamer &OS = *Asm->OutStreamer;
  const MCObjectFileInfo &OFI = *Asm->OutContext.getObjectFileInfo();
  for (size_t K = 0; K != Fragments.size(); ++K) {
    const Fragment &F = Fragments[K];
    if (F.Ranges.empty())
      continue;
    OS.switchSection(
        OFI.getNOSChildSection(*F.Section, "nos.unwind", NOS_CHUNK_UNWIND));
    OS.emitValueToAlignment(Align(8));
    for (const Range &R : F.Ranges) {
      // struct nos_obj_unwind（80 byte）
      OS.AddComment("start");
      emitImageOffset(*Asm, R.Begin);
      OS.AddComment("length");
      Asm->emitLabelDifference(R.End, R.Begin, 8);
      OS.AddComment(Twine("frame: ") +
                    (R.State.Base ? "rbp" : "rsp") + " + " +
                    Twine(R.State.Offset));
      OS.emitInt64(R.State.Base | R.State.Offset);
      static constexpr const char *Names[6] = {"rbx", "rbp", "r12",
                                               "r13", "r14", "r15"};
      for (unsigned I = 0; I != 6; ++I) {
        OS.AddComment(Twine("saved ") + Names[I]);
        OS.emitInt64(R.State.Saved[I]);
      }
      OS.AddComment("scope");
      emitImageOffset(*Asm, Scopes.empty() ? nullptr : Scopes[K]);
    }
  }
}

void NOSException::endFunction(const MachineFunction *MF) {
  if (!Active)
    return;
  bool HasRanges = llvm::any_of(
      Fragments, [](const Fragment &F) { return !F.Ranges.empty(); });
  SmallVector<MCSymbol *, 4> Scopes;
  if (HasRanges && !MF->getLandingPads().empty())
    emitScopeTables(Scopes);
  if (HasRanges)
    emitRecords(Scopes);
  Fragments.clear();
  Active = false;
}
