//===- lib/MC/MCAsmInfoNOS.cpp - .NOS Asm properties ----------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/MC/MCAsmInfoNOS.h"
#include "common/nos.h"
#include "llvm/MC/MCSectionNOS.h"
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
  HasSingleParameterDotFile = false;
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

// 書き方は lib/MC/MCParser/NOSAsmParser.cpp の .nos_chunk。
void MCAsmInfoNOS::printSwitchToSection(const MCSection &Section,
                                        uint32_t Subsection, const Triple &T,
                                        raw_ostream &OS) const {
  const auto &Sec = static_cast<const MCSectionNOS &>(Section);
  OS << "\t.nos_chunk\t";
  printQuotedString(OS, Sec.getName());
  OS << ", " << NOS::chunkKindName(Sec.getChunkKind());
  if (Sec.getChunkFlags() & NOS_CHUNK_KEEP)
    OS << ", keep";
  if (Sec.getTable())
    OS << ", table=" << NOS::tableName(Sec.getTable());
  if (Sec.getEntryBytes())
    OS << ", entry_bytes=" << Sec.getEntryBytes();
  if (!Sec.getAttachedName().empty()) {
    OS << ", attached=";
    printQuotedString(OS, Sec.getAttachedName());
  }
  if (Sec.isUnique())
    OS << ", unique, " << Sec.getUniqueID();
  OS << '\n';
  if (Subsection)
    OS << "\t.subsection\t" << Subsection << '\n';
}
