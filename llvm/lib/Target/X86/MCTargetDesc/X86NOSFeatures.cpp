//===-- X86NOSFeatures.cpp - 命令が要る CPU の機能の名前 ------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "X86NOSFeatures.h"
#include "X86BaseInfo.h"
#include "common/x86_64/cpu_baseline.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/Twine.h"
#include "llvm/MC/MCInst.h"
#include "llvm/Support/ErrorHandling.h"
#include <iterator>

using namespace llvm;

#define GET_X86_NOS_FEATURE_NAMES
#include "X86GenNOSFeatureNames.inc"

static_assert(std::size(X86::NOSInstrFeatureSet) == X86::INSTRUCTION_LIST_END,
              "命令ごとの組の表が命令の数と合わない");

namespace {

// 機能の名前ごとに、x86-64 の下限にあるか。
struct NOSBaseline {
  bool In[std::size(X86::NOSFeatureNames)] = {};

  NOSBaseline() {
    for (auto [I, Name] : enumerate(X86::NOSFeatureNames))
      In[I] = contains(Name);
  }

  static bool contains(StringRef Name) {
    return any_of(cpu_baseline,
                  [&](const cpu_feature &F) { return Name == F.name; });
  }
};

} // namespace

static const NOSBaseline &baseline() {
  static const NOSBaseline B;
  return B;
}

static void addName(SmallVectorImpl<StringRef> &Names, StringRef Name) {
  if (!is_contained(Names, Name))
    Names.push_back(Name);
}

bool X86::hasNOSFeatureNames(unsigned Opcode) {
  assert(Opcode < std::size(NOSInstrFeatureSet) && "命令の番号が表の外にある");
  return NOSInstrFeatureSet[Opcode] != NOSUnnamedFeatureSet;
}

void X86::addNOSFeatures(const MCInst &Inst,
                         SmallVectorImpl<StringRef> &Names) {
  unsigned Opcode = Inst.getOpcode();
  if (!hasNOSFeatureNames(Opcode))
    reportFatalInternalError(
        "命令の番号 " + Twine(Opcode) +
        " が要る機能の名前を、作り手の文書から決められない");

  const NOSBaseline &B = baseline();
  unsigned Set = NOSInstrFeatureSet[Opcode];
  for (unsigned I = NOSFeatureSetBegin[Set], E = NOSFeatureSetBegin[Set + 1];
       I != E; ++I) {
    unsigned Name = NOSFeatureSetNames[I];
    if (!B.In[Name])
      addName(Names, NOSFeatureNames[Name]);
  }

  // r16〜r31 を使う命令と REX2 の前置は、命令がほかに要る物に加えて
  // APX_F を要る（APX の 3.1.4.2 と 3.1.4.3）。APX で足した符号化（EVEX の
  // map 4 など）の名前は上の組にある。
  static constexpr StringLiteral APX = "apx_f";
  static const bool APXInBaseline = NOSBaseline::contains(APX);
  if (APXInBaseline)
    return;
  bool UsesAPX = Inst.getFlags() & X86::IP_USE_REX2;
  for (const MCOperand &Op : Inst)
    UsesAPX |= Op.isReg() && X86II::isApxExtendedReg(Op.getReg());
  if (UsesAPX)
    addName(Names, APX);
}
