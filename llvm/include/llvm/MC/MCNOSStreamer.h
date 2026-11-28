//===- MCNOSStreamer.h ------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_MC_MCNOSSTREAMER_H
#define LLVM_MC_MCNOSSTREAMER_H

#include "llvm/MC/MCObjectStreamer.h"
#include "llvm/Support/Compiler.h"

namespace llvm {

class LLVM_ABI MCNOSStreamer : public MCObjectStreamer {
public:
  MCNOSStreamer(MCContext &Context, std::unique_ptr<MCAsmBackend> TAB,
                std::unique_ptr<MCObjectWriter> OW,
                std::unique_ptr<MCCodeEmitter> Emitter)
      : MCObjectStreamer(Context, std::move(TAB), std::move(OW),
                         std::move(Emitter)) {}

  ~MCNOSStreamer() override;

  /// \name MCStreamer Interface
  /// @{

  void initSections(const MCSubtargetInfo &STI) override;
  void changeSection(MCSection *Section, uint32_t Subsection) override;
  bool emitSymbolAttribute(MCSymbol *Symbol, MCSymbolAttr Attribute) override;
  void emitCommonSymbol(MCSymbol *Symbol, uint64_t Size,
                        Align ByteAlignment) override;
  void emitLocalCommonSymbol(MCSymbol *Symbol, uint64_t Size,
                             Align ByteAlignment) override;
  void emitELFSize(MCSymbol *Symbol, const MCExpr *Value) override;
  void emitNOSContract(MCSymbol *Symbol, StringRef Provider, unsigned Major,
                       unsigned Since) override;
  void emitZerofill(MCSection *Section, MCSymbol *Symbol = nullptr,
                    uint64_t Size = 0, Align ByteAlignment = Align(1),
                    SMLoc Loc = SMLoc()) override;
  void finishImpl() override;

  /// @}
};

} // end namespace llvm

#endif
