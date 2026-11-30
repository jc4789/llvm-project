//===- llvm/MC/MCNOSStreamer.h - .NOS Object Streamer -----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_MC_MCNOSSTREAMER_H
#define LLVM_MC_MCNOSSTREAMER_H

#include "llvm/ADT/StringRef.h"
#include "llvm/MC/MCDirectives.h"
#include "llvm/MC/MCObjectStreamer.h"
#include "llvm/Support/Compiler.h"
#include <cstdint>
#include <memory>

namespace llvm {

class MCAsmBackend;
class MCCodeEmitter;
class MCContext;
class MCExpr;
class MCFragment;
class MCObjectWriter;
class MCSection;
class MCSubtargetInfo;
class MCSymbol;

class LLVM_ABI MCNOSStreamer : public MCObjectStreamer {
public:
  MCNOSStreamer(MCContext &Context, std::unique_ptr<MCAsmBackend> TAB,
                std::unique_ptr<MCObjectWriter> OW,
                std::unique_ptr<MCCodeEmitter> Emitter);

  ~MCNOSStreamer() override = default;

  void initSections(const MCSubtargetInfo &STI) override;
  void changeSection(MCSection *Section, uint32_t Subsection = 0) override;
  void emitLabel(MCSymbol *Symbol, SMLoc Loc = SMLoc()) override;
  void emitLabelAtPos(MCSymbol *Symbol, SMLoc Loc, MCFragment &F,
                      uint64_t Offset) override;
  bool emitSymbolAttribute(MCSymbol *Symbol, MCSymbolAttr Attribute) override;
  void emitCommonSymbol(MCSymbol *Symbol, uint64_t Size,
                        Align ByteAlignment) override;
  void emitLocalCommonSymbol(MCSymbol *Symbol, uint64_t Size,
                             Align ByteAlignment) override;
  void finishImpl() final;

  // Nocturne-specific metadata helpers.
  void emitNOSExport(MCSymbol *Symbol) override;
  void emitNOSImport(MCSymbol *Symbol, StringRef Library,
                     uint64_t Flags = 0) override;
  void emitNOSRepeatable(MCSymbol *Symbol) override;
  void emitNOSKeep() override;
  void emitNOSShape(MCSymbol *Symbol, StringRef ShapeBytes) override;
};

} // end namespace llvm

#endif // LLVM_MC_MCNOSSTREAMER_H
