//===- llvm/MC/MCAsmInfoNOS.h - .NOS Asm info -------------------*- C++ -*-===//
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

class LLVM_ABI MCAsmInfoNOS : public MCAsmInfo {
  virtual void anchor();
  MCSection *getStackSection(MCContext &Ctx, bool Exec) const override;
  void printSwitchToSection(const MCSection &, uint32_t, const Triple &,
                            raw_ostream &) const final;
  bool useCodeAlign(const MCSection &Sec) const final;

protected:
  MCAsmInfoNOS(const MCTargetOptions &Options);
};

} // end namespace llvm

#endif // LLVM_MC_MCASMINFONOS_H
