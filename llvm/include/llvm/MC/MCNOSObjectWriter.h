//===- llvm/MC/MCNOSObjectWriter.h - .NOS Object Writer ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_MC_MCNOSOBJECTWRITER_H
#define LLVM_MC_MCNOSOBJECTWRITER_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/Support/Compiler.h"
#include "llvm/TargetParser/Triple.h"
#include <cstdint>
#include <memory>

namespace llvm {

class MCFixup;
class MCValue;
class raw_pwrite_stream;

/// Target-specific hook for writing Nocturne .NOBJ object files.
class LLVM_ABI MCNOSObjectTargetWriter : public MCObjectTargetWriter {
  const uint64_t Machine;

protected:
  explicit MCNOSObjectTargetWriter(uint64_t Machine) : Machine(Machine) {}

public:
  ~MCNOSObjectTargetWriter() override = default;

  Triple::ObjectFormatType getFormat() const override { return Triple::NOS; }
  static bool classof(const MCObjectTargetWriter *W) {
    return W->getFormat() == Triple::NOS;
  }

  uint64_t getMachine() const { return Machine; }

  /// Map a target fixup and MCValue to one of the NOS_RELOC_* kinds (or 0 on
  /// error, after reporting a diagnostic).
  virtual uint64_t getRelocKind(const MCFixup &Fixup, const MCValue &Target,
                                bool IsPCRel) const = 0;

  /// Extra CPU feature IDs (NOS_X86_64_*) required beyond the baseline.
  virtual ArrayRef<uint64_t> getFeatures() const { return {}; }
};

/// Create a .NOBJ object file writer.
LLVM_ABI std::unique_ptr<MCObjectWriter>
createNOSObjectWriter(std::unique_ptr<MCNOSObjectTargetWriter> MOTW,
                      raw_pwrite_stream &OS);

} // end namespace llvm

#endif // LLVM_MC_MCNOSOBJECTWRITER_H
