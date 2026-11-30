//===- llvm/MC/MCSectionNOS.h - .NOS Machine Code Sections ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_MC_MCSECTIONNOS_H
#define LLVM_MC_MCSECTIONNOS_H

#include "llvm/ADT/StringRef.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/MC/MCSection.h"
#include "llvm/Support/Compiler.h"
#include <cstdint>

namespace llvm {

class MCContext;
class MCSymbolNOS;

namespace NOS {

/// Canonical textual name for a NOS_CHUNK_* kind (for asm output/parsing).
LLVM_ABI StringRef chunkKindName(uint64_t Kind);

/// Parse a textual chunk kind name into NOS_CHUNK_*, or 0 if unrecognized.
LLVM_ABI uint64_t parseChunkKind(StringRef Name);

} // end namespace NOS

/// A chunk in a Nocturne .NOBJ object file (docs/nos.md §5.1).
class LLVM_ABI MCSectionNOS final : public MCSection {
  friend class MCContext;

  uint64_t ChunkKind;
  uint64_t ChunkFlags;
  StringRef AttachedName;
  const MCSymbolNOS *ComdatSym;
  const MCSection *LinkedTo;
  unsigned UniqueID;
  uint64_t Priority = NOS_NO_INDEX;

  MCSectionNOS(StringRef Name, uint64_t ChunkKind, uint64_t ChunkFlags,
               StringRef AttachedName, const MCSymbolNOS *ComdatSym,
               unsigned UniqueID, const MCSection *LinkedTo, MCSymbol *Begin)
      : MCSection(Name, /*IsText=*/ChunkKind == NOS_CHUNK_CODE,
                  /*IsBss=*/isChunkBss(ChunkKind), Begin),
        ChunkKind(ChunkKind), ChunkFlags(ChunkFlags),
        AttachedName(AttachedName), ComdatSym(ComdatSym), LinkedTo(LinkedTo),
        UniqueID(UniqueID) {}

public:
  static bool isChunkBss(uint64_t Kind) {
    return Kind == NOS_CHUNK_ZERO || Kind == NOS_CHUNK_THREAD_ZERO;
  }

  uint64_t getChunkKind() const { return ChunkKind; }

  uint64_t getChunkFlags() const { return ChunkFlags; }
  void setChunkFlags(uint64_t F) { ChunkFlags = F; }
  void addChunkFlags(uint64_t F) { ChunkFlags |= F; }
  bool hasKeep() const { return (ChunkFlags & NOS_CHUNK_KEEP) != 0; }

  uint64_t getPriority() const { return Priority; }
  void setPriority(uint64_t P) { Priority = P; }

  StringRef getAttachedName() const { return AttachedName; }
  const MCSymbolNOS *getComdatSym() const { return ComdatSym; }
  const MCSection *getLinkedTo() const { return LinkedTo; }

  unsigned getUniqueID() const { return UniqueID; }
  bool isUnique() const { return UniqueID != NonUniqueID; }
};

} // end namespace llvm

#endif // LLVM_MC_MCSECTIONNOS_H
