//===- lib/MC/MCNOSStreamer.cpp - .NOS Object Output ----------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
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
#include "llvm/Support/Alignment.h"
#include <cstring>

using namespace llvm;

MCNOSStreamer::MCNOSStreamer(MCContext &Context,
                             std::unique_ptr<MCAsmBackend> TAB,
                             std::unique_ptr<MCObjectWriter> OW,
                             std::unique_ptr<MCCodeEmitter> Emitter)
    : MCObjectStreamer(Context, std::move(TAB), std::move(OW),
                       std::move(Emitter)) {}

void MCNOSStreamer::initSections(const MCSubtargetInfo &STI) {
  MCContext &Ctx = getContext();
  switchSection(Ctx.getObjectFileInfo()->getTextSection());
  emitCodeAlignment(Align(Ctx.getObjectFileInfo()->getTextSectionAlignment()),
                    STI);
}

void MCNOSStreamer::changeSection(MCSection *Section, uint32_t Subsection) {
  MCObjectStreamer::changeSection(Section, Subsection);
  auto *Sym = static_cast<MCSymbolNOS *>(Section->getBeginSymbol());
  Sym->setSectionSym(true);
  Sym->setScope(NOS_SCOPE_LOCAL);
}

void MCNOSStreamer::emitLabel(MCSymbol *S, SMLoc Loc) {
  auto *Symbol = static_cast<MCSymbolNOS *>(S);
  MCObjectStreamer::emitLabel(Symbol, Loc);

  const auto &Sec = static_cast<const MCSectionNOS &>(*getCurrentSectionOnly());
  uint64_t Kind = Sec.getChunkKind();
  if (Kind == NOS_CHUNK_THREAD_DATA || Kind == NOS_CHUNK_THREAD_ZERO)
    Symbol->setThread();
}

void MCNOSStreamer::emitLabelAtPos(MCSymbol *S, SMLoc Loc, MCFragment &F,
                                   uint64_t Offset) {
  auto *Symbol = static_cast<MCSymbolNOS *>(S);
  MCObjectStreamer::emitLabelAtPos(Symbol, Loc, F, Offset);

  const auto &Sec = static_cast<const MCSectionNOS &>(*getCurrentSectionOnly());
  uint64_t Kind = Sec.getChunkKind();
  if (Kind == NOS_CHUNK_THREAD_DATA || Kind == NOS_CHUNK_THREAD_ZERO)
    Symbol->setThread();
}

bool MCNOSStreamer::emitSymbolAttribute(MCSymbol *S, MCSymbolAttr Attribute) {
  auto *Symbol = static_cast<MCSymbolNOS *>(S);
  getAssembler().registerSymbol(*Symbol);

  switch (Attribute) {
  case MCSA_Global:
    Symbol->setScope(NOS_SCOPE_IMAGE);
    return true;
  case MCSA_Local:
    Symbol->setScope(NOS_SCOPE_LOCAL);
    return true;
  case MCSA_WeakDefinition:
  case MCSA_WeakDefAutoPrivate:
    // Strictly C++ inline/template duplicate deduplication (REPEATABLE), never
    // ELF weak-symbol override or weak undefined references (docs/nos.md §5.2).
    Symbol->setScope(NOS_SCOPE_IMAGE);
    Symbol->setRepeatable();
    return true;
  case MCSA_NoDeadStrip:
  case MCSA_Cold:
    return true;
  case MCSA_Exported:
    Symbol->setExport();
    return true;
  default:
    return false;
  }
}

void MCNOSStreamer::emitCommonSymbol(MCSymbol *S, uint64_t Size,
                                     Align ByteAlignment) {
  auto *Symbol = static_cast<MCSymbolNOS *>(S);
  getAssembler().registerSymbol(*Symbol);
  if (!Symbol->isScopeSet())
    Symbol->setScope(NOS_SCOPE_IMAGE);
  if (Symbol->getScope() == NOS_SCOPE_IMAGE)
    Symbol->setRepeatable();
  Symbol->setSize(Size);

  MCContext &Ctx = getContext();
  MCSection *Sec =
      Ctx.getNOSSection(Twine("nos.zero.") + Symbol->getName(), NOS_CHUNK_ZERO);
  pushSection();
  switchSection(Sec);
  emitValueToAlignment(ByteAlignment);
  emitLabel(Symbol);
  emitZeros(Size);
  popSection();
}

void MCNOSStreamer::emitLocalCommonSymbol(MCSymbol *S, uint64_t Size,
                                          Align ByteAlignment) {
  auto *Symbol = static_cast<MCSymbolNOS *>(S);
  getAssembler().registerSymbol(*Symbol);
  Symbol->setScope(NOS_SCOPE_LOCAL);
  emitCommonSymbol(Symbol, Size, ByteAlignment);
}

void MCNOSStreamer::emitNOSExport(MCSymbol *S) {
  auto *Symbol = static_cast<MCSymbolNOS *>(S);
  getAssembler().registerSymbol(*Symbol);
  Symbol->setExport();
}

void MCNOSStreamer::emitNOSImport(MCSymbol *S, StringRef Library,
                                  uint64_t Flags) {
  auto *Symbol = static_cast<MCSymbolNOS *>(S);
  getAssembler().registerSymbol(*Symbol);
  MCContext &Ctx = getContext();
  StringRef PersistentLib;
  if (!Library.empty()) {
    char *Buf = static_cast<char *>(Ctx.allocate(Library.size(), 1));
    std::memcpy(Buf, Library.data(), Library.size());
    PersistentLib = StringRef(Buf, Library.size());
  }
  Symbol->setImport(PersistentLib, Flags);
}

void MCNOSStreamer::emitNOSRepeatable(MCSymbol *S) {
  auto *Symbol = static_cast<MCSymbolNOS *>(S);
  getAssembler().registerSymbol(*Symbol);
  Symbol->setScope(NOS_SCOPE_IMAGE);
  Symbol->setRepeatable();
}

void MCNOSStreamer::emitNOSKeep() {
  if (auto *Sec = static_cast<MCSectionNOS *>(getCurrentSectionOnly()))
    Sec->addChunkFlags(NOS_CHUNK_KEEP);
}

void MCNOSStreamer::emitNOSShape(MCSymbol *S, StringRef ShapeBytes) {
  auto *Symbol = static_cast<MCSymbolNOS *>(S);
  MCContext &Ctx = getContext();
  StringRef PersistentShape;
  if (!ShapeBytes.empty()) {
    char *Buf = static_cast<char *>(Ctx.allocate(ShapeBytes.size(), 1));
    std::memcpy(Buf, ShapeBytes.data(), ShapeBytes.size());
    PersistentShape = StringRef(Buf, ShapeBytes.size());
  }
  Symbol->setShape(PersistentShape);
}

void MCNOSStreamer::finishImpl() {
  emitFrames();
  this->MCObjectStreamer::finishImpl();
}
