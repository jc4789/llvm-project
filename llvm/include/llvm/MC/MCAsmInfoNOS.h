//===- MCAsmInfoNOS.h -------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_MC_MCASMINFONOS_H
#define LLVM_MC_MCASMINFONOS_H

#include "llvm/MC/MCAsmInfo.h"

namespace llvm {

/// .NOS のアセンブリの構文。セクションの切り替えは
///   .section 名前, @役割[, retain][, merge=要素の大きさ][, strings]
///            [, group=シンボル][, parent=シンボル][, priority=番号]
///            [, dwarf=部分][, unique=番号]
/// で、属性の意味は nos.h の struct nos_section。役割を書かなければ名前から
/// 決まる（NOS::nameDefaults）。
class LLVM_ABI MCAsmInfoNOS : public MCAsmInfo {
  virtual void anchor();
  void printSwitchToSection(const MCSection &, uint32_t, const Triple &,
                            raw_ostream &) const final;
  bool useCodeAlign(const MCSection &Sec) const final;

protected:
  MCAsmInfoNOS(const MCTargetOptions &Options);
};

} // end namespace llvm

#endif
