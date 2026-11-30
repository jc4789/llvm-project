//===- NOSException.cpp - Nocturne の巻き戻しの表 -------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 出す物（docs/nos.md §3.8, §5.1、llvm/BinaryFormat/nos.h）：
// - 記録 struct nos_unwind：関数の塊に紐づく NOS_CHUNK_UNWIND の塊
//   nos.unwind<接尾辞>。start と language は NOS_RELOC_IMAGE64（.quad sym@NOS_IMAGE）。
// - 言語の表：同じ親の NOS_CHUNK_CONSTANT の塊 nos.constant.unwind<接尾辞>。
//   関数の部分（塊）ごとに struct nos_unwind_language と sites を置き、
//   actions と types は関数で一つ。
// - handler と型の情報の 8 byte の欄：同じ親の NOS_CHUNK_CONSTANT の塊
//   nos.constant.bound.unwind<接尾辞>（NOS_RELOC_ABSOLUTE64 なので、リンカーが
//   BOUND 領域に置く）。
//
//===----------------------------------------------------------------------===//

#include "NOSException.h"
#include "llvm/BinaryFormat/nos.h"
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
#include "llvm/MC/MCStreamer.h"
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
    F.Base = NOS_UNWIND_FRAME_RBP;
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
  auto Spec = Asm.MAI->getSpecifierForName("NOS_IMAGE");
  assert(Spec && "target MCAsmInfo must register NOS_IMAGE specifier");
  OS.emitValue(MCSymbolRefExpr::create(S, *Spec, Asm.OutContext), 8);
}

void NOSException::emitLanguageTables(SmallVectorImpl<MCSymbol *> &Tables) {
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

  // 動作の鎖。LandingPadInfo::TypeIds は節の逆順（片付けがあれば先頭が 0）
  // なので、後ろの項から前の項へ鎖をつなぎ、最後の項（最初の節）を頭にする。
  // 同じ (type, next) の項は一つにする（鎖の後ろの部分を共有する）。
  SmallVector<std::pair<uint64_t, uint64_t>, 16> Actions;
  DenseMap<std::pair<uint64_t, uint64_t>, uint64_t> ActionIndex;
  SmallVector<unsigned, 16> FirstActions;
  bool Typed = false;
  for (const LandingPadInfo *LP : LandingPads) {
    uint64_t Next = 0;
    for (int TypeID : LP->TypeIds) {
      if (TypeID < 0) {
        Ctx.reportError(SMLoc(),
                        "関数 " + MF.getName() +
                            "：投げてよい型の並び（landingpad の filter）は "
                            "Nocturne の言語の表（§0）に無い");
        return;
      }
      std::pair<uint64_t, uint64_t> Key(uint64_t(TypeID), Next);
      auto [It, Inserted] = ActionIndex.try_emplace(Key, Actions.size());
      if (Inserted)
        Actions.push_back(Key);
      Next = It->second + 1;
      if (TypeID > 0 && TypeInfos[TypeID - 1])
        Typed = true;
    }
    FirstActions.push_back(Next);
  }

  SmallVector<CallSiteEntry, 64> CallSites;
  SmallVector<CallSiteRange, 4> CallSiteRanges;
  computeCallSiteTable(CallSites, CallSiteRanges, LandingPads, FirstActions);
  if (CallSiteRanges.size() != Fragments.size()) {
    Ctx.reportError(SMLoc(), "関数 " + MF.getName() +
                                 "：呼び出しの場所の表の部分の数が、関数の"
                                 "セクションの部分の数と違う");
    return;
  }

  MCSection &Main = *Fragments.front().Section;
  // 型を照らす関数と型の情報のアドレスの欄。型を見る捕捉が無ければ、
  // personality を指さない（Rust と、片付けと catch (...) だけの関数）。
  MCSymbol *HandlerSlot = nullptr;
  SmallVector<MCSymbol *, 8> TypeSlots(TypeInfos.size(), nullptr);
  if (Typed || llvm::any_of(TypeInfos, [](const GlobalValue *G) { return G; })) {
    OS.switchSection(OFI.getNOSChildSection(Main, "nos.constant.bound.unwind",
                                            NOS_CHUNK_CONSTANT));
    OS.emitValueToAlignment(Align(8));
    if (Typed) {
      const Function &F = MF.getFunction();
      const auto *Handler = F.hasPersonalityFn()
                                ? dyn_cast<GlobalValue>(
                                      F.getPersonalityFn()->stripPointerCasts())
                                : nullptr;
      if (!Handler) {
        Ctx.reportError(SMLoc(), "関数 " + MF.getName() +
                                     "：型を見る捕捉があるのに、型を照らす"
                                     "関数（personality）が無い");
        return;
      }
      HandlerSlot = Asm->createTempSymbol("nos_handler");
      OS.emitLabel(HandlerSlot);
      OS.AddComment("型を照らす関数");
      OS.emitValue(MCSymbolRefExpr::create(Asm->getSymbol(Handler), Ctx), 8);
    }
    for (size_t I = 0; I != TypeInfos.size(); ++I) {
      if (!TypeInfos[I])
        continue;
      TypeSlots[I] = Asm->createTempSymbol("nos_type");
      OS.emitLabel(TypeSlots[I]);
      OS.AddComment("型 " + Twine(I + 1));
      OS.emitValue(MCSymbolRefExpr::create(Asm->getSymbol(TypeInfos[I]), Ctx),
                   8);
    }
  }

  OS.switchSection(
      OFI.getNOSChildSection(Main, "nos.constant.unwind", NOS_CHUNK_CONSTANT));
  OS.emitValueToAlignment(Align(8));
  MCSymbol *ActionsSym =
      Actions.empty() ? nullptr : Asm->createTempSymbol("nos_actions");
  MCSymbol *TypesSym =
      TypeInfos.empty() ? nullptr : Asm->createTempSymbol("nos_types");
  for (const CallSiteRange &Range : CallSiteRanges) {
    MCSymbol *Table = Asm->createTempSymbol("nos_language");
    Tables.push_back(Table);
    size_t Count = Range.CallSiteEndIdx - Range.CallSiteBeginIdx;
    MCSymbol *Sites = Count ? Asm->createTempSymbol("nos_sites") : nullptr;
    OS.emitLabel(Table);
    OS.AddComment("handler");
    emitImageOffset(*Asm, HandlerSlot);
    OS.AddComment("sites");
    emitImageOffset(*Asm, Sites);
    OS.AddComment("site_count");
    OS.emitInt64(Count);
    OS.AddComment("actions");
    emitImageOffset(*Asm, ActionsSym);
    OS.AddComment("action_count");
    OS.emitInt64(Actions.size());
    OS.AddComment("types");
    emitImageOffset(*Asm, TypesSym);
    OS.AddComment("type_count");
    OS.emitInt64(TypeInfos.size());
    if (!Sites)
      continue;
    OS.emitLabel(Sites);
    for (size_t I = Range.CallSiteBeginIdx; I != Range.CallSiteEndIdx; ++I) {
      const CallSiteEntry &S = CallSites[I];
      MCSymbol *Begin = S.BeginLabel ? S.BeginLabel : Range.FragmentBeginLabel;
      MCSymbol *End = S.EndLabel ? S.EndLabel : Range.FragmentEndLabel;
      OS.AddComment("start");
      emitImageOffset(*Asm, Begin);
      OS.AddComment("length");
      Asm->emitLabelDifference(End, Begin, 8);
      OS.AddComment("landing");
      emitImageOffset(*Asm, S.LPad ? S.LPad->LandingPadLabel : nullptr);
      OS.AddComment("action");
      OS.emitInt64(S.Action);
    }
  }
  if (ActionsSym) {
    OS.emitLabel(ActionsSym);
    for (auto [Type, Next] : Actions) {
      OS.AddComment("type");
      OS.emitInt64(Type);
      OS.AddComment("next");
      OS.emitInt64(Next);
    }
  }
  if (TypesSym) {
    OS.emitLabel(TypesSym);
    for (size_t I = 0; I != TypeInfos.size(); ++I) {
      OS.AddComment(TypeSlots[I] ? "型 " + Twine(I + 1) : "どの型も");
      emitImageOffset(*Asm, TypeSlots[I]);
    }
  }
}

void NOSException::emitRecords(ArrayRef<MCSymbol *> Tables) {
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
      OS.AddComment("language");
      emitImageOffset(*Asm, Tables.empty() ? nullptr : Tables[K]);
    }
  }
}

void NOSException::endFunction(const MachineFunction *MF) {
  if (!Active)
    return;
  bool HasRanges = llvm::any_of(
      Fragments, [](const Fragment &F) { return !F.Ranges.empty(); });
  SmallVector<MCSymbol *, 4> Tables;
  if (HasRanges && !MF->getLandingPads().empty())
    emitLanguageTables(Tables);
  if (HasRanges)
    emitRecords(Tables);
  Fragments.clear();
  Active = false;
}
