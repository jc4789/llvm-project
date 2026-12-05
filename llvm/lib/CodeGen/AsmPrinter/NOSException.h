//===- NOSException.h - Nocturne の巻き戻しの表 -----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 関数の巻き戻しの記録（struct nos_obj_unwind）と、捕捉と片付けのスコープの表
// （struct nos_unwind_scope・nos_unwind_site・nos_unwind_clause）を出す
// （docs/nos.md の 3.8・5.1、docs/nocturne-native-abi.md の §0）。
//
// 記録のフレームの戻し方は、フレームを組む所が関数ごとに一つ作る
// （TargetFrameLowering::getNOSUnwindFrame）。記録は、呼び出しを持つ関数の塊
// ごとに一つで、塊の全体を覆う。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_CODEGEN_ASMPRINTER_NOSEXCEPTION_H
#define LLVM_LIB_CODEGEN_ASMPRINTER_NOSEXCEPTION_H

#include "EHStreamer.h"
#include "llvm/ADT/MapVector.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/CodeGen/TargetFrameLowering.h"

namespace llvm {

class GlobalValue;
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

private:
  /// 関数の塊の一つ（基本ブロックの区画と関数の分割で、関数は複数の塊に
  /// 分かれる）。
  struct Fragment {
    MCSection *Section;
    MCSymbol *Begin;
    MCSymbol *End = nullptr;
    bool HasCalls;
  };

  /// GV（型の記録か、型を照らす関数）の番地を持つ語。語は BOUND に置かれ、
  /// GV が同じイメージの物なら補正の対象の語、インポートならインポートの語に
  /// なる（docs/nos.md の 3.8）。
  MCSymbol *wordFor(const GlobalValue *GV);
  /// 旗 STOP だけを持ち、場所も節も持たないスコープ。
  MCSymbol *stopScope();
  /// 塊ごとのスコープ（無ければ nullptr）を Scopes に書く。
  void emitScopes(const MachineFunction &MF, bool Stop,
                  SmallVectorImpl<MCSymbol *> &Scopes);
  void emitRecords(const MachineFunction &MF,
                   const TargetFrameLowering::NOSUnwindFrame &Frame,
                   ArrayRef<MCSymbol *> Scopes);

  bool Active = false;
  SmallVector<Fragment, 1> Fragments;
  /// モジュールの語（endModule で出す）。
  MapVector<const GlobalValue *, MCSymbol *> Words;
  MCSymbol *StopScope = nullptr;
};

} // namespace llvm

#endif
