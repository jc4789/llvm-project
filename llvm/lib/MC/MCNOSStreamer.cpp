//===- MCNOSStreamer.cpp --------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS のオブジェクト（llvm/BinaryFormat/nos.h）を書くストリーマー。
//
//===----------------------------------------------------------------------===//

#include "llvm/MC/MCNOSStreamer.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCCodeEmitter.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCObjectFileInfo.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCSectionNOS.h"
#include "llvm/MC/MCSymbolNOS.h"

using namespace llvm;

MCNOSStreamer::~MCNOSStreamer() = default;

void MCNOSStreamer::initSections(const MCSubtargetInfo &STI) {
  MCContext &Ctx = getContext();
  switchSection(Ctx.getObjectFileInfo()->getTextSection());
  emitCodeAlignment(Align(Ctx.getObjectFileInfo()->getTextSectionAlignment()),
                    STI);
}

void MCNOSStreamer::changeSection(MCSection *Section, uint32_t Subsection) {
  auto *Sec = static_cast<const MCSectionNOS *>(Section);
  if (const MCSymbol *Group = Sec->getGroup())
    getAssembler().registerSymbol(*Group);
  if (const MCSymbol *Parent = Sec->getParent())
    getAssembler().registerSymbol(*Parent);
  MCObjectStreamer::changeSection(Section, Subsection);
}

bool MCNOSStreamer::emitSymbolAttribute(MCSymbol *S, MCSymbolAttr Attribute) {
  auto *Symbol = static_cast<MCSymbolNOS *>(S);
  getAssembler().registerSymbol(*Symbol);

  switch (Attribute) {
  case MCSA_Global:
    Symbol->setExternal(true);
    return true;
  case MCSA_Weak:
  case MCSA_WeakReference:
    Symbol->setExternal(true);
    Symbol->setWeak(true);
    return true;
  case MCSA_Local:
    Symbol->setExternal(false);
    Symbol->setWeak(false);
    return true;
  case MCSA_Hidden:
  case MCSA_Internal:
    Symbol->setVisibility(NOS_VISIBILITY_IMAGE);
    return true;
  case MCSA_Protected:
    Symbol->setVisibility(NOS_VISIBILITY_EXPORTABLE);
    return true;
  case MCSA_ELF_TypeFunction:
    Symbol->setType(NOS_SYMBOL_FUNCTION);
    return true;
  case MCSA_ELF_TypeObject:
    Symbol->setType(NOS_SYMBOL_DATA);
    return true;
  case MCSA_ELF_TypeTLS:
    Symbol->setType(NOS_SYMBOL_TLS);
    return true;
  case MCSA_ELF_TypeNoType:
    Symbol->setType(NOS_SYMBOL_NONE);
    return true;
  // .NOS に置き場所のない属性。
  case MCSA_Invalid:
  case MCSA_Cold:
  case MCSA_ELF_TypeIndFunction:
  case MCSA_ELF_TypeCommon:
  case MCSA_ELF_TypeGnuUniqueObject:
  case MCSA_LGlobal:
  case MCSA_Extern:
  case MCSA_Exported:
  case MCSA_IndirectSymbol:
  case MCSA_LazyReference:
  case MCSA_NoDeadStrip:
  case MCSA_SymbolResolver:
  case MCSA_AltEntry:
  case MCSA_PrivateExtern:
  case MCSA_Reference:
  case MCSA_WeakDefinition:
  case MCSA_WeakDefAutoPrivate:
  case MCSA_WeakAntiDep:
  case MCSA_Memtag:
  case MCSA_OSLinkage:
  case MCSA_XPLinkage:
    return false;
  }
  llvm_unreachable("MCSymbolAttr に無い属性");
}

void MCNOSStreamer::emitCommonSymbol(MCSymbol *S, uint64_t Size,
                                     Align ByteAlignment) {
  getContext().reportError(getStartTokLoc(),
                           ".NOS に common シンボルは無い：" + S->getName());
}

void MCNOSStreamer::emitLocalCommonSymbol(MCSymbol *S, uint64_t Size,
                                          Align ByteAlignment) {
  auto *Symbol = static_cast<MCSymbolNOS *>(S);
  getAssembler().registerSymbol(*Symbol);
  Symbol->setExternal(false);
  Symbol->setType(NOS_SYMBOL_DATA);

  MCSectionSubPair Previous = getCurrentSection();
  switchSection(getContext().getObjectFileInfo()->getBSSSection());
  emitValueToAlignment(ByteAlignment, 0, 1, 0);
  emitLabel(Symbol);
  emitZeros(Size);
  switchSection(Previous.first, Previous.second);
  Symbol->setSize(MCConstantExpr::create(Size, getContext()));
}

void MCNOSStreamer::emitELFSize(MCSymbol *Symbol, const MCExpr *Value) {
  static_cast<MCSymbolNOS *>(Symbol)->setSize(Value);
}

void MCNOSStreamer::emitNOSContract(MCSymbol *Symbol, StringRef Provider,
                                    unsigned Major, unsigned Since) {
  // 参照の記録だけで、シンボルを表に入れない：使われないシンボルは書かれず、
  // 定義されたシンボルの記録は書き手が捨てる（NOSObjectWriter）。
  static_cast<MCSymbolNOS *>(Symbol)->setContract(
      getContext().allocateString(Provider), Major, Since);
}

void MCNOSStreamer::emitZerofill(MCSection *Section, MCSymbol *Symbol,
                                 uint64_t Size, Align ByteAlignment,
                                 SMLoc Loc) {
  getContext().reportError(Loc, ".NOS に .zerofill は無い");
}

void MCNOSStreamer::finishImpl() {
  emitFrames();
  MCObjectStreamer::finishImpl();
}
