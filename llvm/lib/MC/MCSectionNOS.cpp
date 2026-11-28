//===- MCSectionNOS.cpp ---------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/MC/MCSectionNOS.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/Support/ErrorHandling.h"
#include <cstring>
#include <optional>

using namespace llvm;

MCSectionNOS::MCSectionNOS(StringRef Name, unsigned Role, unsigned Flags,
                           unsigned EntryBytes, unsigned Priority,
                           unsigned DwarfPart, const MCSymbolNOS *Group,
                           const MCSymbolNOS *Parent, unsigned UniqueID,
                           MCSymbol *Begin)
    : MCSection(Name, Role == NOS_ROLE_CODE,
                Role == NOS_ROLE_ZERO || Role == NOS_ROLE_TLS_ZERO, Begin),
      Role(Role), Flags(Flags), EntryBytes(EntryBytes), Priority(Priority),
      DwarfPart(DwarfPart), UniqueID(UniqueID), Group(Group), Parent(Parent) {}

/// Name が Prefix そのものか、Prefix + "." で始まるか。
static bool isNameOrChild(StringRef Name, StringRef Prefix) {
  if (!Name.starts_with(Prefix))
    return false;
  return Name.size() == Prefix.size() || Name[Prefix.size()] == '.';
}

/// .init_array と .fini_array の名前の後ろの番号。番号がなければ
/// NOS_PRIORITY_DEFAULT、番号の形でなければ空。
static std::optional<unsigned> structorPriority(StringRef Name,
                                                StringRef Prefix) {
  if (Name.size() == Prefix.size())
    return NOS_PRIORITY_DEFAULT;
  unsigned Priority;
  if (Name.drop_front(Prefix.size() + 1).getAsInteger(10, Priority) ||
      Priority > NOS_PRIORITY_DEFAULT)
    return std::nullopt;
  return Priority;
}

NOS::NameDefaults NOS::nameDefaults(StringRef Name) {
  NameDefaults D;
  if (isNameOrChild(Name, ".text"))
    D.Role = NOS_ROLE_CODE;
  else if (isNameOrChild(Name, ".rodata") ||
           isNameOrChild(Name, ".gcc_except_table"))
    D.Role = NOS_ROLE_CONSTANT;
  else if (isNameOrChild(Name, ".data"))
    D.Role = NOS_ROLE_DATA;
  else if (isNameOrChild(Name, ".bss"))
    D.Role = NOS_ROLE_ZERO;
  else if (isNameOrChild(Name, ".tdata"))
    D.Role = NOS_ROLE_TLS_DATA;
  else if (isNameOrChild(Name, ".tbss"))
    D.Role = NOS_ROLE_TLS_ZERO;
  else if (Name == ".eh_frame")
    D.Role = NOS_ROLE_UNWIND;
  else if (Name.starts_with("nos."))
    D.Role = NOS_ROLE_DECLARATION;
  else if (Name == ".llvmbc" || Name == ".llvmcmd")
    D.Role = NOS_ROLE_BLOB;
  else if (isNameOrChild(Name, ".stack_sizes"))
    D.Role = NOS_ROLE_STACK_SIZES;
  else if (isNameOrChild(Name, ".init_array")) {
    if (std::optional<unsigned> P = structorPriority(Name, ".init_array")) {
      D.Role = NOS_ROLE_INIT;
      D.Priority = *P;
    }
  } else if (isNameOrChild(Name, ".fini_array")) {
    if (std::optional<unsigned> P = structorPriority(Name, ".fini_array")) {
      D.Role = NOS_ROLE_FINI;
      D.Priority = *P;
    }
  } else if (Name.starts_with(".debug_")) {
    if (unsigned Part = dwarfPartFromName(Name.drop_front(strlen(".debug_")))) {
      D.Role = NOS_ROLE_DEBUG;
      D.DwarfPart = Part;
    }
  }
  return D;
}

unsigned NOS::roleFromName(StringRef Name) {
  return StringSwitch<unsigned>(Name)
      .Case("code", NOS_ROLE_CODE)
      .Case("constant", NOS_ROLE_CONSTANT)
      .Case("data", NOS_ROLE_DATA)
      .Case("zero", NOS_ROLE_ZERO)
      .Case("tls_data", NOS_ROLE_TLS_DATA)
      .Case("tls_zero", NOS_ROLE_TLS_ZERO)
      .Case("init", NOS_ROLE_INIT)
      .Case("fini", NOS_ROLE_FINI)
      .Case("unwind", NOS_ROLE_UNWIND)
      .Case("debug", NOS_ROLE_DEBUG)
      .Case("declaration", NOS_ROLE_DECLARATION)
      .Case("blob", NOS_ROLE_BLOB)
      .Case("stack_sizes", NOS_ROLE_STACK_SIZES)
      .Default(0);
}

StringRef NOS::roleName(unsigned Role) {
  switch (static_cast<nos_role>(Role)) {
  case NOS_ROLE_CODE:
    return "code";
  case NOS_ROLE_CONSTANT:
    return "constant";
  case NOS_ROLE_DATA:
    return "data";
  case NOS_ROLE_ZERO:
    return "zero";
  case NOS_ROLE_TLS_DATA:
    return "tls_data";
  case NOS_ROLE_TLS_ZERO:
    return "tls_zero";
  case NOS_ROLE_INIT:
    return "init";
  case NOS_ROLE_FINI:
    return "fini";
  case NOS_ROLE_UNWIND:
    return "unwind";
  case NOS_ROLE_DEBUG:
    return "debug";
  case NOS_ROLE_DECLARATION:
    return "declaration";
  case NOS_ROLE_BLOB:
    return "blob";
  case NOS_ROLE_STACK_SIZES:
    return "stack_sizes";
  }
  llvm_unreachable("enum nos_role に無い役割");
}

bool NOS::isMappedRole(unsigned Role) {
  switch (static_cast<nos_role>(Role)) {
  case NOS_ROLE_CODE:
  case NOS_ROLE_CONSTANT:
  case NOS_ROLE_DATA:
  case NOS_ROLE_ZERO:
  case NOS_ROLE_TLS_DATA:
  case NOS_ROLE_TLS_ZERO:
  case NOS_ROLE_INIT:
  case NOS_ROLE_FINI:
  case NOS_ROLE_UNWIND:
    return true;
  // DWARF とフレームの記録は DETACHED のテーブル、宣言はスライスのテーブル、
  // BLOB は BLOBS に移り、マップしない。
  case NOS_ROLE_DEBUG:
  case NOS_ROLE_DECLARATION:
  case NOS_ROLE_BLOB:
  case NOS_ROLE_STACK_SIZES:
    return false;
  }
  llvm_unreachable("enum nos_role に無い役割");
}

unsigned NOS::dwarfPartFromName(StringRef Name) {
  return StringSwitch<unsigned>(Name)
      .Case("info", NOS_DWARF_INFO)
      .Case("abbrev", NOS_DWARF_ABBREV)
      .Case("line", NOS_DWARF_LINE)
      .Case("line_str", NOS_DWARF_LINE_STR)
      .Case("str", NOS_DWARF_STR)
      .Case("str_offsets", NOS_DWARF_STR_OFFSETS)
      .Case("addr", NOS_DWARF_ADDR)
      .Case("rnglists", NOS_DWARF_RNGLISTS)
      .Case("loclists", NOS_DWARF_LOCLISTS)
      .Case("aranges", NOS_DWARF_ARANGES)
      .Case("names", NOS_DWARF_NAMES)
      .Case("frame", NOS_DWARF_FRAME)
      .Case("macro", NOS_DWARF_MACRO)
      .Case("ranges", NOS_DWARF_RANGES)
      .Case("loc", NOS_DWARF_LOC)
      .Case("types", NOS_DWARF_TYPES)
      .Case("pubnames", NOS_DWARF_PUBNAMES)
      .Case("pubtypes", NOS_DWARF_PUBTYPES)
      .Default(0);
}

StringRef NOS::dwarfPartName(unsigned Part) {
  switch (static_cast<nos_dwarf>(Part)) {
  case NOS_DWARF_INFO:
    return "info";
  case NOS_DWARF_ABBREV:
    return "abbrev";
  case NOS_DWARF_LINE:
    return "line";
  case NOS_DWARF_LINE_STR:
    return "line_str";
  case NOS_DWARF_STR:
    return "str";
  case NOS_DWARF_STR_OFFSETS:
    return "str_offsets";
  case NOS_DWARF_ADDR:
    return "addr";
  case NOS_DWARF_RNGLISTS:
    return "rnglists";
  case NOS_DWARF_LOCLISTS:
    return "loclists";
  case NOS_DWARF_ARANGES:
    return "aranges";
  case NOS_DWARF_NAMES:
    return "names";
  case NOS_DWARF_FRAME:
    return "frame";
  case NOS_DWARF_MACRO:
    return "macro";
  case NOS_DWARF_RANGES:
    return "ranges";
  case NOS_DWARF_LOC:
    return "loc";
  case NOS_DWARF_TYPES:
    return "types";
  case NOS_DWARF_PUBNAMES:
    return "pubnames";
  case NOS_DWARF_PUBTYPES:
    return "pubtypes";
  }
  llvm_unreachable("enum nos_dwarf に無い部分");
}

bool NOS::isDeclarationName(StringRef Name) {
  return Name == NOS_SECTION_REQUIRES || Name == NOS_SECTION_PROVIDES ||
         Name == NOS_SECTION_DRIVER || Name == NOS_SECTION_RULES ||
         Name == NOS_SECTION_KERNEL;
}
