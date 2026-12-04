//===- NOSMetadata.h - .NOS の名前の印 --------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// IR の印（llvm/IR/NOSAttributes.h）と、コンパイラーが作る外の名前への呼び出し
// から、オブジェクトの名前の印（Nocturne の docs/nos.md の 5.2、5.3）を
// MCStreamer へ出す：エクスポート、インポート、転送、関数の任意の道、前提の
// 機能、表の塊、REPEATABLE、呼び出しの形の印。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_CODEGEN_ASMPRINTER_NOSMETADATA_H
#define LLVM_LIB_CODEGEN_ASMPRINTER_NOSMETADATA_H

#include "llvm/ADT/MapVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/CodeGen/AsmPrinterHandler.h"
#include "llvm/Support/Allocator.h"
#include "llvm/Support/StringSaver.h"
#include <string>

namespace llvm {

class LLVM_LIBRARY_VISIBILITY NOSMetadata : public AsmPrinterHandler {
  AsmPrinter &Asm;
  const Module *M = nullptr;
  /// コンパイラーが作る呼び出しの外の名前と、その形の印の bytes（出てくる順）。
  /// 呼び出しごとの形が食い違うか、IR の型から作れなければ空。名前は関数の
  /// 記録より長く生きる Names に写す。
  BumpPtrAllocator Allocator;
  StringSaver Names{Allocator};
  MapVector<StringRef, std::string> ExternalCalls;

public:
  explicit NOSMetadata(AsmPrinter &Asm) : Asm(Asm) {}

  void beginModule(Module *Mod) override { M = Mod; }
  void endModule() override;
  void beginFunction(const MachineFunction *MF) override {}
  void endFunction(const MachineFunction *MF) override;
};

} // namespace llvm

#endif // LLVM_LIB_CODEGEN_ASMPRINTER_NOSMETADATA_H
