//===- NOSDebug.h - .NOS のデバッグ情報 -------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// IR の行の情報（DILocation）から、オブジェクトのデバッグ情報の表（Nocturne の
// docs/nos.md の 10 章：関数、行、展開）を MCStreamer へ出す。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_CODEGEN_ASMPRINTER_NOSDEBUG_H
#define LLVM_LIB_CODEGEN_ASMPRINTER_NOSDEBUG_H

#include "llvm/ADT/DenseMap.h"
#include "llvm/CodeGen/AsmPrinterHandler.h"
#include <cstdint>
#include <string>

namespace llvm {

class AsmPrinter;
class DIFile;
class DILocation;
class DISubprogram;
class MCSymbol;

class LLVM_LIBRARY_VISIBILITY NOSDebug : public AsmPrinterHandler {
  AsmPrinter &Asm;
  /// モジュールが行の情報を持つ。
  bool Active = false;
  /// 今の関数のデマングルした名前。行の情報を持たない関数では空。
  std::string Name;
  /// 今の塊の中の関数の始まり（基本ブロックの区画ごとに一つ）。
  MCSymbol *Begin = nullptr;
  /// 前に行の項を作った位置。
  const DILocation *Previous = nullptr;
  /// 展開した場所（inlinedAt）ごとの展開の項の番号。項はモジュールで一つの並び。
  DenseMap<const DILocation *, uint64_t> Inlines;

  uint64_t inlineIndex(const DILocation *At, const DISubprogram *Callee);

public:
  explicit NOSDebug(AsmPrinter &Asm) : Asm(Asm) {}

  void beginModule(Module *M) override;
  void endModule() override {}
  void beginFunction(const MachineFunction *MF) override;
  void endFunction(const MachineFunction *MF) override {}
  void beginBasicBlockSection(const MachineBasicBlock &MBB) override;
  void endBasicBlockSection(const MachineBasicBlock &MBB) override;
  void beginInstruction(const MachineInstr *MI) override;
};

} // namespace llvm

#endif // LLVM_LIB_CODEGEN_ASMPRINTER_NOSDEBUG_H
