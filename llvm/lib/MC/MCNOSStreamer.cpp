//===- lib/MC/MCNOSStreamer.cpp - .NOS Object Streamer --------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 印（docs/nos.md の 5.3）を名前と書き手に記録し、命令ごとに要る機能の名前を
// 塊に記録する（5.1）。
//
//===----------------------------------------------------------------------===//

#include "llvm/MC/MCNOSStreamer.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCCodeEmitter.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCNOSObjectWriter.h"
#include "llvm/MC/MCObjectFileInfo.h"
#include "llvm/MC/MCSectionNOS.h"
#include "llvm/MC/MCSymbolNOS.h"

using namespace llvm;

MCNOSStreamer::MCNOSStreamer(MCContext &Context,
                             std::unique_ptr<MCAsmBackend> TAB,
                             std::unique_ptr<MCObjectWriter> OW,
                             std::unique_ptr<MCCodeEmitter> Emitter)
    : MCObjectStreamer(Context, std::move(TAB), std::move(OW),
                       std::move(Emitter)) {}

NOSObjectWriter &MCNOSStreamer::getWriter() {
  return static_cast<NOSObjectWriter &>(getAssembler().getWriter());
}

void MCNOSStreamer::initSections(const MCSubtargetInfo &STI) {
  switchSection(getContext().getObjectFileInfo()->getTextSection());
}

void MCNOSStreamer::emitInstruction(const MCInst &Inst,
                                    const MCSubtargetInfo &STI) {
  getWriter().addInstruction(
      static_cast<const MCSectionNOS &>(*getCurrentSectionOnly()), Inst);
  emitInstructionBody(Inst, STI);
}

void MCNOSStreamer::emitInstructionBody(const MCInst &Inst,
                                        const MCSubtargetInfo &STI) {
  MCObjectStreamer::emitInstruction(Inst, STI);
}

static const MCSymbolNOS &asNOS(MCSymbol *S) {
  return *static_cast<const MCSymbolNOS *>(S);
}

bool MCNOSStreamer::emitSymbolAttribute(MCSymbol *Symbol,
                                        MCSymbolAttr Attribute) {
  getAssembler().registerSymbol(*Symbol);
  const MCSymbolNOS &S = asNOS(Symbol);
  switch (Attribute) {
  case MCSA_Global:
    asNOS(Symbol).setExternal(true);
    return true;
  case MCSA_Local:
    asNOS(Symbol).setExternal(false);
    return true;
  // 同じ定義を複数のオブジェクトが持つ名前（5.2）。定義の無い名前に付ければ、
  // 書き手が誤りにする（.NOS は弱い参照を持たない）。
  case MCSA_Weak:
  case MCSA_WeakDefinition:
  case MCSA_WeakDefAutoPrivate:
    asNOS(Symbol).setExternal(true);
    S.addMarks(NOS_SYM_REPEATABLE);
    return true;
  case MCSA_ELF_TypeFunction:
    S.addMarks(NOS_SYM_FUNCTION);
    return true;
  case MCSA_ELF_TypeTLS:
    S.addMarks(NOS_SYM_THREAD);
    return true;
  case MCSA_ELF_TypeObject:
  case MCSA_Cold:
    return true;
  case MCSA_NoDeadStrip:
    S.setKeep();
    return true;
  case MCSA_Exported:
    emitNOSExport(Symbol, /*Gate=*/false);
    return true;
  default:
    return false;
  }
}

void MCNOSStreamer::emitCommonSymbol(MCSymbol *Symbol, uint64_t Size,
                                     Align ByteAlignment) {
  // 仮の定義は、名前ごとの ZERO の塊にする。イメージの中で見える物は、同じ大きさ
  // の定義を一つにまとめる（REPEATABLE）。
  getAssembler().registerSymbol(*Symbol);
  if (asNOS(Symbol).isExternal())
    asNOS(Symbol).addMarks(NOS_SYM_REPEATABLE);
  MCSection *Sec = getContext().getNOSSection(
      Twine("nos.zero.") + Symbol->getName(), NOS_CHUNK_ZERO);
  pushSection();
  switchSection(Sec);
  emitValueToAlignment(ByteAlignment);
  emitLabel(Symbol);
  emitZeros(Size);
  popSection();
}

void MCNOSStreamer::emitLocalCommonSymbol(MCSymbol *Symbol, uint64_t Size,
                                          Align ByteAlignment) {
  asNOS(Symbol).setExternal(false);
  emitCommonSymbol(Symbol, Size, ByteAlignment);
}

void MCNOSStreamer::finishImpl() {
  // DWARF の CFI はオブジェクトに入らない。巻き戻しの記録は UNWIND の塊にある
  // （docs/nos.md の 3.8）。
  if (!getDwarfFrameInfos().empty())
    getContext().reportError(
        SMLoc(),
        ".cfi_* の指示は .NOS に無い（巻き戻しの記録は UNWIND の塊に書く）");
  MCObjectStreamer::finishImpl();
}

void MCNOSStreamer::emitNOSExport(MCSymbol *Symbol, bool Gate) {
  getAssembler().registerSymbol(*Symbol);
  asNOS(Symbol).setExternal(true);
  asNOS(Symbol).addMarks(NOS_SYM_EXPORT | (Gate ? NOS_SYM_GATE : 0));
}

void MCNOSStreamer::emitNOSImport(MCSymbol *Symbol, StringRef Library,
                                  bool Optional) {
  getAssembler().registerSymbol(*Symbol);
  asNOS(Symbol).setExternal(true);
  asNOS(Symbol).setImport(getContext().allocateString(Library), Optional);
}

void MCNOSStreamer::emitNOSForward(MCSymbol *Symbol, StringRef Library) {
  getAssembler().registerSymbol(*Symbol);
  asNOS(Symbol).setExternal(true);
  asNOS(Symbol).setForward(getContext().allocateString(Library));
}

void MCNOSStreamer::emitNOSPath(MCSymbol *Base, MCSymbol *Path,
                                StringRef Condition) {
  getAssembler().registerSymbol(*Base);
  getAssembler().registerSymbol(*Path);
  getWriter().addPath(Base, Path, Condition, SMLoc());
}

void MCNOSStreamer::emitNOSAssumes(MCSymbol *Symbol, StringRef Features) {
  getAssembler().registerSymbol(*Symbol);
  asNOS(Symbol).setAssumes(getContext().allocateString(Features));
}

void MCNOSStreamer::emitNOSTable(MCSymbol *Symbol, StringRef Table) {
  getAssembler().registerSymbol(*Symbol);
  uint64_t Kind = NOS::chunkTable(Table);
  if (!Kind) {
    getContext().reportError(SMLoc(), "表「" + Table +
                                          "」は表の塊になれる表の名前でない");
    return;
  }
  asNOS(Symbol).setTable(Kind);
}

void MCNOSStreamer::emitNOSRepeatable(MCSymbol *Symbol) {
  emitSymbolAttribute(Symbol, MCSA_WeakDefinition);
}

void MCNOSStreamer::emitNOSShape(MCSymbol *Symbol, StringRef ShapeBytes) {
  if (ShapeBytes.size() % 8) {
    getContext().reportError(SMLoc(), "名前「" + Symbol->getName() +
                                          "」の形の印が 8 byte の倍数でない");
    return;
  }
  asNOS(Symbol).setShape(getContext().allocateString(ShapeBytes));
}

void MCNOSStreamer::emitNOSBranchTargets() { getWriter().setBranchTargets(); }

void MCNOSStreamer::emitNOSName(MCSymbol *Symbol, StringRef Name) {
  if (Name.empty()) {
    getContext().reportError(SMLoc(), "名前「" + Symbol->getName() +
                                          "」に付ける名前が空");
    return;
  }
  getAssembler().registerSymbol(*Symbol);
  asNOS(Symbol).setWrittenName(getContext().allocateString(Name));
}

void MCNOSStreamer::emitNOSDebugFunction(MCSymbol *Function, MCSymbol *End,
                                         StringRef Name) {
  getAssembler().registerSymbol(*Function);
  getWriter().addDebugFunction(Function, End, Name);
}

void MCNOSStreamer::emitNOSDebugInline(uint64_t Index, StringRef Name,
                                       StringRef File, uint64_t Line,
                                       uint64_t Column, uint64_t Parent) {
  getWriter().addDebugInline(Index, Name, File, Line, Column, Parent);
}

void MCNOSStreamer::emitNOSDebugLine(MCSymbol *Function, MCSymbol *Label,
                                     StringRef File, uint64_t Line,
                                     uint64_t Column, uint64_t Inlined) {
  getWriter().addDebugLine(Function, Label, File, Line, Column, Inlined);
}
