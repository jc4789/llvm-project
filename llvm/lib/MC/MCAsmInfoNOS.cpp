//===- MCAsmInfoNOS.cpp ---------------------------------------------------===//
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

MCAsmInfoNOS::MCAsmInfoNOS(const MCTargetOptions &Options)
    : MCAsmInfo(Options) {
  InternalSymbolPrefix = ".L";
  // 弱い参照と弱い別名も .weak で書く（結合 WEAK）。
  WeakRefDirective = "\t.weak\t";
  // .NOS に common シンボルは無い。0 で埋めるローカルの変数は .lcomm で
  // ZERO のセクションに置く。
  LCOMMDirectiveAlignmentType = LCOMM::ByteAlignment;
}

bool MCAsmInfoNOS::useCodeAlign(const MCSection &Sec) const {
  return static_cast<const MCSectionNOS &>(Sec).getRole() == NOS_ROLE_CODE;
}

/// 名前を、そのまま書けなければ引用符で囲んで書く。
static void printSectionName(raw_ostream &OS, StringRef Name) {
  if (!Name.empty() &&
      Name.find_first_not_of("0123456789_.$abcdefghijklmnopqrstuvwxyz"
                             "ABCDEFGHIJKLMNOPQRSTUVWXYZ") == StringRef::npos) {
    OS << Name;
    return;
  }
  OS << '"';
  OS.write_escaped(Name);
  OS << '"';
}

void MCAsmInfoNOS::printSwitchToSection(const MCSection &Section,
                                        uint32_t Subsection, const Triple &T,
                                        raw_ostream &OS) const {
  auto &Sec = static_cast<const MCSectionNOS &>(Section);
  NOS::NameDefaults D = NOS::nameDefaults(Sec.getName());
  bool Plain = !Sec.getFlags() && !Sec.getGroup() && !Sec.getParent() &&
               !Sec.isUnique() && D.Role == Sec.getRole();
  if (Plain && shouldOmitSectionDirective(Sec.getName())) {
    OS << '\t' << Sec.getName();
  } else {
    OS << "\t.section\t";
    printSectionName(OS, Sec.getName());
    OS << ", @" << NOS::roleName(Sec.getRole());
    if (Sec.getFlags() & NOS_SECTION_RETAIN)
      OS << ", retain";
    if (Sec.getFlags() & NOS_SECTION_MERGE)
      OS << ", merge=" << Sec.getEntryBytes();
    if (Sec.getFlags() & NOS_SECTION_STRINGS)
      OS << ", strings";
    if (const MCSymbolNOS *G = Sec.getGroup()) {
      OS << ", group=";
      G->print(OS, this);
    }
    if (const MCSymbolNOS *P = Sec.getParent()) {
      OS << ", parent=";
      P->print(OS, this);
    }
    if (Sec.getRole() == NOS_ROLE_INIT || Sec.getRole() == NOS_ROLE_FINI)
      OS << ", priority=" << Sec.getPriority();
    if (Sec.getRole() == NOS_ROLE_DEBUG)
      OS << ", dwarf=" << NOS::dwarfPartName(Sec.getDwarfPart());
    if (Sec.isUnique())
      OS << ", unique=" << Sec.getUniqueID();
  }
  OS << '\n';
  if (Subsection)
    OS << "\t.subsection\t" << Subsection << '\n';
}
