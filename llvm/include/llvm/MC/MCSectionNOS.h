//===- MCSectionNOS.h -------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS（Nocturne の実行ファイル形式、llvm/BinaryFormat/nos.h）のオブジェクトの
// セクション。値の意味は nos.h の struct nos_section が決める。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_MC_MCSECTIONNOS_H
#define LLVM_MC_MCSECTIONNOS_H

#include "llvm/ADT/StringRef.h"
#include "llvm/MC/MCSection.h"
#include "llvm/Support/Compiler.h"

namespace llvm {

class MCSymbol;
class MCSymbolNOS;

namespace NOS {

/// INIT と FINI のセクションの、名前に番号がない時の priority。
constexpr unsigned DefaultPriority = 65535;

/// セクションの名前から決まる値（nos.h の enum nos_role と宣言の規則）。
/// Role が 0 なら、名前から役割は決まらない。
struct NameDefaults {
  unsigned Role = 0;
  unsigned Priority = 0;
  unsigned DwarfPart = 0;
};

/// .text・.text.* は CODE、.rodata・.rodata.*・.gcc_except_table・
/// .gcc_except_table.* は CONSTANT、.data・.data.* は DATA、.bss・.bss.* は
/// ZERO、.tdata・.tdata.* は TLS_DATA、.tbss・.tbss.* は TLS_ZERO、
/// .init_array・.init_array.<番号> は INIT、.fini_array・.fini_array.<番号> は
/// FINI、.eh_frame は UNWIND、.debug_<部分> は DEBUG、nos. で始まる名前は
/// DECLARATION、.llvmbc と .llvmcmd は BLOB。
LLVM_ABI NameDefaults nameDefaults(StringRef Name);

/// アセンブラーの構文の役割の名前（@code など）。知らない名前は 0。
LLVM_ABI unsigned roleFromName(StringRef Name);
LLVM_ABI StringRef roleName(unsigned Role);

/// 役割のセクションが、イメージの実行中のメモリに置かれるか。
LLVM_ABI bool isMappedRole(unsigned Role);

/// DWARF の部分の名前（DWARF 5 の 7.1 の名前から .debug_ を除いたもの）。
/// 知らない名前は 0。
LLVM_ABI unsigned dwarfPartFromName(StringRef Name);
LLVM_ABI StringRef dwarfPartName(unsigned Part);

/// DECLARATION のセクションに使える名前（nos.h の「宣言」の NOS_SECTION_*）。
LLVM_ABI bool isDeclarationName(StringRef Name);

} // namespace NOS

class LLVM_ABI MCSectionNOS final : public MCSection {
  unsigned Role;
  unsigned Flags;
  unsigned EntryBytes;
  unsigned Priority;
  unsigned DwarfPart;
  unsigned UniqueID;
  /// グループを名づけるシンボル（規則は NOS_GROUP_FIRST）。なければ null。
  const MCSymbolNOS *Group;
  /// 親のセクションの中のシンボル。親が残る時だけ、このセクションが残る。
  const MCSymbolNOS *Parent;

  friend class MCContext;
  MCSectionNOS(StringRef Name, unsigned Role, unsigned Flags,
               unsigned EntryBytes, unsigned Priority, unsigned DwarfPart,
               const MCSymbolNOS *Group, const MCSymbolNOS *Parent,
               unsigned UniqueID, MCSymbol *Begin);

public:
  unsigned getRole() const { return Role; }
  unsigned getFlags() const { return Flags; }
  unsigned getEntryBytes() const { return EntryBytes; }
  unsigned getPriority() const { return Priority; }
  unsigned getDwarfPart() const { return DwarfPart; }
  const MCSymbolNOS *getGroup() const { return Group; }
  const MCSymbolNOS *getParent() const { return Parent; }
  bool isUnique() const { return UniqueID != NonUniqueID; }
  unsigned getUniqueID() const { return UniqueID; }
};

} // end namespace llvm

#endif
