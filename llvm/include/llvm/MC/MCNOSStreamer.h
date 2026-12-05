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

#include "llvm/MC/MCObjectStreamer.h"
#include "llvm/Support/Compiler.h"
#include <memory>

namespace llvm {

class NOSObjectWriter;

class LLVM_ABI MCNOSStreamer : public MCObjectStreamer {
public:
  MCNOSStreamer(MCContext &Context, std::unique_ptr<MCAsmBackend> TAB,
                std::unique_ptr<MCObjectWriter> OW,
                std::unique_ptr<MCCodeEmitter> Emitter);
  ~MCNOSStreamer() override = default;

  void initSections(const MCSubtargetInfo &STI) override;
  void emitInstruction(const MCInst &Inst,
                       const MCSubtargetInfo &STI) final;
  bool emitSymbolAttribute(MCSymbol *Symbol, MCSymbolAttr Attribute) override;
  void emitCommonSymbol(MCSymbol *Symbol, uint64_t Size,
                        Align ByteAlignment) override;
  void emitLocalCommonSymbol(MCSymbol *Symbol, uint64_t Size,
                             Align ByteAlignment) override;
  void finishImpl() override;

  void emitNOSExport(MCSymbol *Symbol, bool Gate) override;
  void emitNOSImport(MCSymbol *Symbol, StringRef Library,
                     bool Optional) override;
  void emitNOSForward(MCSymbol *Symbol, StringRef Library) override;
  void emitNOSPath(MCSymbol *Base, MCSymbol *Path,
                   StringRef Condition) override;
  void emitNOSAssumes(MCSymbol *Symbol, StringRef Features) override;
  void emitNOSTable(MCSymbol *Symbol, StringRef Table) override;
  void emitNOSRepeatable(MCSymbol *Symbol) override;
  void emitNOSShape(MCSymbol *Symbol, StringRef ShapeBytes) override;
  void emitNOSBranchTargets() override;
  void emitNOSName(MCSymbol *Symbol, StringRef Name) override;
  void emitNOSDebugFunction(MCSymbol *Function, MCSymbol *End,
                            StringRef Name) override;
  void emitNOSDebugInline(uint64_t Index, StringRef Name, StringRef File,
                          uint64_t Line, uint64_t Column,
                          uint64_t Parent) override;
  void emitNOSDebugLine(MCSymbol *Function, MCSymbol *Label, StringRef File,
                        uint64_t Line, uint64_t Column,
                        uint64_t Inlined) override;

protected:
  /// 命令を中身に出す。命令の機能の名前は emitInstruction が先に記録する。
  virtual void emitInstructionBody(const MCInst &Inst,
                                   const MCSubtargetInfo &STI);

private:
  NOSObjectWriter &getWriter();
};

} // end namespace llvm

#endif // LLVM_MC_MCNOSSTREAMER_H
