//===- llvm/MC/MCNOSObjectWriter.h - .NOS Object Writer ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOBJ の書き手（docs/nos.md の 5 章）。全体を記憶の上に組み、木の読み手
// （common/nos_read.h の nos_read）に通してから書く。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_MC_MCNOSOBJECTWRITER_H
#define LLVM_MC_MCNOSOBJECTWRITER_H

#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SetVector.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/SMLoc.h"
#include "llvm/TargetParser/Triple.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace llvm {

class MCFixup;
class MCInst;
class MCSectionNOS;
class MCSymbol;
class MCSymbolNOS;
class MCValue;
class raw_pwrite_stream;

/// アーキテクチャーごとの部分。共通の書き手は、アーキテクチャーの名前と、命令が
/// 要る機能の名前と、書き換えの種類を、ここからだけ引く。
class LLVM_ABI MCNOSObjectTargetWriter : public MCObjectTargetWriter {
public:
  ~MCNOSObjectTargetWriter() override = default;

  Triple::ObjectFormatType getFormat() const override { return Triple::NOS; }
  static bool classof(const MCObjectTargetWriter *W) {
    return W->getFormat() == Triple::NOS;
  }

  /// ARCHITECTURES の名前（docs/nos.md の 3.11）。
  virtual StringRef getArchitectureName() const = 0;

  /// Inst が要る機能の名前のうち、下限の外の物を Names に足す。名前の文字列は
  /// 書き手より長く生きる。
  virtual void addInstructionFeatures(const MCInst &Inst,
                                      SmallVectorImpl<StringRef> &Names) const = 0;

  /// 書き換えの種類（enum nos_reloc_kind）。書けなければ誤りを報せて 0。
  virtual uint64_t getRelocKind(const MCFixup &Fixup, const MCValue &Target,
                                bool IsPCRel) const = 0;
};

class LLVM_ABI NOSObjectWriter final : public MCObjectWriter {
public:
  NOSObjectWriter(std::unique_ptr<MCNOSObjectTargetWriter> TargetWriter,
                  raw_pwrite_stream &OS);
  ~NOSObjectWriter() override;

  MCNOSObjectTargetWriter &getTargetWriter() const { return *TargetWriter; }

  /// Sec に出した命令の機能の名前を、塊の機能に足す。
  void addInstruction(const MCSectionNOS &Sec, const MCInst &Inst);

  /// 関数の任意の道（docs/nos.md の 3.12、5.3）。照らす順に呼ぶ。
  void addPath(const MCSymbol *Base, const MCSymbol *Path, StringRef Condition,
               SMLoc Loc);

  /// このオブジェクトの間接の分岐の先が、全部着地の命令で始まる。
  void setBranchTargets() { BranchTargets = true; }

  /// デバッグ情報（docs/nos.md の 10 章）。MCStreamer の emitNOSDebug* と同じ。
  void addDebugFunction(const MCSymbol *Function, const MCSymbol *End,
                        StringRef Name);
  void addDebugInline(uint64_t Index, StringRef Name, StringRef File,
                      uint64_t Line, uint64_t Column, uint64_t Parent);
  void addDebugLine(const MCSymbol *Function, const MCSymbol *Label,
                    StringRef File, uint64_t Line, uint64_t Column,
                    uint64_t Inlined);

  void setAssembler(MCAssembler *A) override;
  void reset() override;
  void recordRelocation(const MCFragment &F, const MCFixup &Fixup,
                        MCValue Target, uint64_t &FixedValue) override;
  uint64_t writeObject() override;

private:
  struct Relocation {
    uint64_t Offset;
    const MCSymbolNOS *Symbol; // 相手の名前を持たない種類は nullptr
    uint64_t Kind;
    int64_t Addend;
  };
  struct Path {
    const MCSymbolNOS *Base;
    const MCSymbolNOS *Entry;
    std::string Condition;
    SMLoc Loc;
  };
  struct DebugFunction {
    const MCSymbol *Begin;
    const MCSymbol *End;
    std::string Name;
  };
  struct DebugInline {
    std::string Name;
    std::string File;
    uint64_t Line;
    uint64_t Column;
    uint64_t Parent;
  };
  struct DebugLine {
    const MCSymbol *Function;
    const MCSymbol *Label;
    std::string File;
    uint64_t Line;
    uint64_t Column;
    uint64_t Inlined;
  };

  std::unique_ptr<MCNOSObjectTargetWriter> TargetWriter;
  raw_pwrite_stream &OS;
  DenseMap<const MCSectionNOS *, std::vector<Relocation>> Relocations;
  DenseMap<const MCSectionNOS *, SmallSetVector<StringRef, 4>> Features;
  std::vector<Path> Paths;
  std::vector<DebugFunction> DebugFunctions;
  std::vector<DebugInline> DebugInlines;
  std::vector<DebugLine> DebugLines;
  bool BranchTargets = false;
};

LLVM_ABI std::unique_ptr<MCObjectWriter>
createNOSObjectWriter(std::unique_ptr<MCNOSObjectTargetWriter> TargetWriter,
                      raw_pwrite_stream &OS);

} // end namespace llvm

#endif // LLVM_MC_MCNOSOBJECTWRITER_H
