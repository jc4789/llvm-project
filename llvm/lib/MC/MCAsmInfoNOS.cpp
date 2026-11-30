//===- lib/MC/MCAsmInfoNOS.cpp - .NOS Asm properties ----------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/MC/MCAsmInfoNOS.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/MC/MCSectionNOS.h"
#include "llvm/MC/MCSymbolNOS.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

void MCAsmInfoNOS::anchor() {}

MCSection *MCAsmInfoNOS::getStackSection(MCContext &Ctx, bool Exec) const {
  // .NOS has no .note.GNU-stack section; non-executable stacks are enforced by
  // the OS and image regions (docs/nos.md §3.2).
  return nullptr;
}

bool MCAsmInfoNOS::useCodeAlign(const MCSection &Sec) const {
  return static_cast<const MCSectionNOS &>(Sec).getChunkKind() ==
         NOS_CHUNK_CODE;
}

MCAsmInfoNOS::MCAsmInfoNOS(const MCTargetOptions &Options)
    : MCAsmInfo(Options) {
  HasIdentDirective = false;
  HasPreferredAlignment = true;
  HasDotTypeDotSizeDirective = false;
  InternalSymbolPrefix = ".L";
  WeakDirective = "\t.nos_repeatable\t";
  // .NOS has only two scopes (LOCAL and IMAGE) plus explicit export/import
  // marks (docs/nos.md §5.2, §5.3); no ELF visibility tiers or weak symbols.
  HiddenVisibilityAttr = MCSA_Invalid;
  HiddenDeclarationVisibilityAttr = MCSA_Invalid;
  ProtectedVisibilityAttr = MCSA_Invalid;
  ExportedVisibilityAttr = MCSA_Invalid;
}

static void printQuotedString(raw_ostream &OS, StringRef S) {
  OS << '"';
  for (char C : S) {
    if (C == '"' || C == '\\')
      OS << '\\';
    OS << C;
  }
  OS << '"';
}

void MCAsmInfoNOS::printSwitchToSection(const MCSection &Section,
                                        uint32_t Subsection, const Triple &T,
                                        raw_ostream &OS) const {
  const auto &Sec = static_cast<const MCSectionNOS &>(Section);
  OS << "\t.nos_chunk\t";
  printQuotedString(OS, Sec.getName());
  OS << ", " << NOS::chunkKindName(Sec.getChunkKind());

  uint64_t Flags = Sec.getChunkFlags();
  if (Flags & NOS_CHUNK_KEEP)
    OS << ", keep";
  if (Flags & NOS_CHUNK_DRIVER)
    OS << ", driver";
  if (Flags & NOS_CHUNK_DRIVER_RULES)
    OS << ", driver_rules";
  if (Flags & NOS_CHUNK_KERNEL)
    OS << ", kernel";
  if (Flags & NOS_CHUNK_FORWARDS)
    OS << ", forwards";

  if (Sec.getChunkKind() == NOS_CHUNK_ATTACHED &&
      !Sec.getAttachedName().empty()) {
    OS << ", attached=";
    printQuotedString(OS, Sec.getAttachedName());
  }

  if (Sec.getPriority() != NOS_NO_INDEX)
    OS << ", priority=" << Sec.getPriority();

  if (Sec.isUnique())
    OS << ", unique, " << Sec.getUniqueID();

  OS << '\n';

  if (Subsection)
    OS << "\t.subsection\t" << Subsection << '\n';
}
