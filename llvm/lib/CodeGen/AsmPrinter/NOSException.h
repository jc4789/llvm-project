//===- NOSException.h - Nocturne の巻き戻しの表 -----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Nocturne の平坦 64 bit 巻き戻し記録とスコープ表（docs/nocturne-native-abi.md §0、
// llvm/BinaryFormat/nos.h の struct nos_obj_unwind / nos_unwind_scope /
// nos_unwind_site / nos_unwind_clause）を出す。
//
// 記録の F と保存の場所は、フレームの組み立てが出した CFI_INSTRUCTION の
// 並び（CFIInstrInserter と CFIFixup の後なので、命令の並びの順に読めば、
// どの命令の所でも正しい）を、呼び出しの命令の所で読んで決める。記録は、
// 呼び出しの所の状態が同じ範囲ごとに一つ。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_CODEGEN_ASMPRINTER_NOSEXCEPTION_H
#define LLVM_LIB_CODEGEN_ASMPRINTER_NOSEXCEPTION_H

#include "EHStreamer.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include <array>
#include <utility>

namespace llvm {

class GlobalValue;
class MCCFIInstruction;
class MCSection;
class MCSymbol;

class LLVM_LIBRARY_VISIBILITY NOSException : public EHStreamer {
public:
  NOSException(AsmPrinter *A);
  ~NOSException() override;

  void endModule() override;
  void beginFunction(const MachineFunction *MF) override;
  void markFunctionEnd() override {}
  void endFunction(const MachineFunction *MF) override;
  void beginBasicBlockSection(const MachineBasicBlock &MBB) override;
  void endBasicBlockSection(const MachineBasicBlock &MBB) override;

  /// フレームの組み立ての CFI の命令を一つ読む（AsmPrinter の
  /// emitCFIInstruction が、出す前に渡す）。
  void frameInstruction(const MCCFIInstruction &Inst);
  /// 呼び出しの命令の前に呼ぶ。
  void beginCall(const MachineInstr &MI);

private:
  /// 呼び出しの所のフレームの状態。記録の frame と saved になる。
  struct Frame {
    uint64_t Base = 0;               ///< NOS_UNWIND_FRAME_POINTER か 0
    uint64_t Offset = 0;             ///< F の基準のレジスターからの差
    std::array<uint64_t, 6> Saved{}; ///< nos_obj_unwind の saved
    bool operator==(const Frame &O) const {
      return Base == O.Base && Offset == O.Offset && Saved == O.Saved;
    }
    bool operator!=(const Frame &O) const { return !(*this == O); }
  };

  /// CFI の規則の一行（CFA と、記録が持つレジスターの保存の場所）。
  struct Row {
    unsigned CfaRegister = 0;
    int64_t CfaOffset = 0;
    /// CFA がレジスターと差で決まる（式でない）。
    bool CfaKnown = true;
    /// 戻りのアドレスが [CFA - 8] にある。
    bool ReturnKnown = true;
    /// 記録の saved の順のレジスターの、CFA からの差。0 は保存していない。
    std::array<int64_t, 6> Saved{};
    /// 保存の場所が CFA からの差で書ける（別のレジスターや式でない）。
    std::array<bool, 6> SavedKnown{true, true, true, true, true, true};
  };

  struct Range {
    MCSymbol *Begin;
    MCSymbol *End;
    Frame State;
  };

  /// 関数のセクションの一つの部分（-fbasic-block-sections と分割で、関数は
  /// 複数のセクションに分かれる）。
  struct Fragment {
    MCSection *Section;
    MCSymbol *Begin;
    MCSymbol *End = nullptr;
    SmallVector<Range, 1> Ranges;
    // 開いている範囲。
    MCSymbol *RangeBegin;
    bool HaveState = false;
    Frame State;
  };

  /// 今の行から、呼び出しの所の状態を作る。書けなければ理由を返す。
  std::string frameAt(Frame &F) const;
  /// x86-64 のレジスターの DWARF の番号から、記録の saved の番号。無ければ -1。
  int savedIndex(unsigned DwarfRegister) const;
  void unsupported(const Twine &Why);
  MCSymbol *getOrCreateMatcherSlot(const GlobalValue *MatcherGV);
  void emitScopeTables(SmallVectorImpl<MCSymbol *> &Scopes);
  void emitRecords(ArrayRef<MCSymbol *> Scopes);

  // レジスターの DWARF の番号（beginModule の後に引く）。
  unsigned DwarfRSP = 0, DwarfRBP = 0, DwarfRIP = 0;
  std::array<unsigned, 6> DwarfSaved{};

  bool Active = false;   ///< この関数に記録を作る
  bool Reported = false; ///< この関数の書けないフレームをもう報告した
  Row Current;
  SmallVector<Row, 2> Remembered;
  SmallVector<Fragment, 1> Fragments;

  // 型照合関数（personality）ごとの 1 語 BOUND スロット（REPEATABLE で
  // イメージ全体で 1 語に重複排除される）。
  DenseMap<const GlobalValue *, MCSymbol *> MatcherSlotMap;
  SmallVector<std::pair<const GlobalValue *, MCSymbol *>, 2> MatcherSlots;
};

} // namespace llvm

#endif
