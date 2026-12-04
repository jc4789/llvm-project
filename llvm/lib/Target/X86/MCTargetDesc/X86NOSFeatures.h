//===-- X86NOSFeatures.h - 命令が要る CPU の機能の名前 ----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// X86 の命令が要る CPU の機能の名前（docs/nos.md の 3.11、5.1、
// docs/nocturne-native-abi.md の §0）。命令ごとの名前は
// X86InstrFeatureNames.td。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_X86_MCTARGETDESC_X86NOSFEATURES_H
#define LLVM_LIB_TARGET_X86_MCTARGETDESC_X86NOSFEATURES_H

#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"

namespace llvm {
class MCInst;
} // namespace llvm

namespace llvm::X86 {

/// Inst が要る機能の名前のうち、x86-64 の下限の外の物を Names に足す。
void addNOSFeatures(const MCInst &Inst, SmallVectorImpl<StringRef> &Names);

/// 命令 Opcode が要る機能の名前を、作り手の文書から決められるか。決められない
/// 命令は、.NOS のオブジェクトに出せない（docs/nos.md の 3.11）。
bool hasNOSFeatureNames(unsigned Opcode);

} // namespace llvm::X86

#endif // LLVM_LIB_TARGET_X86_MCTARGETDESC_X86NOSFEATURES_H
