//===- llvm/MC/MCSectionNOS.h - .NOS Machine Code Sections ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOBJ の塊（docs/nos.md の 5.1）。塊は名前を持たないので、MC の名前はテキストの
// 出力と同じ塊を引くためだけにある。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_MC_MCSECTIONNOS_H
#define LLVM_MC_MCSECTIONNOS_H

#include "common/nos.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/MC/MCSection.h"
#include "llvm/Support/Compiler.h"
#include <cstdint>
#include <string>

namespace llvm {

class MCContext;

namespace NOS {

/// 塊の種類の名前（common/nos_read.h の nos_rule_chunk の名前を小文字にした物）。
LLVM_ABI std::string chunkKindName(uint64_t Kind);
/// 名前から塊の種類を引く。無ければ 0。
LLVM_ABI uint64_t chunkKind(StringRef Name);

/// 表の塊になれる表の名前（docs/nos.md の 5.3：表の種類の名前を小文字にした物）。
LLVM_ABI std::string tableName(uint64_t Table);
/// 名前から、表の塊になれる表の種類を引く。無ければ 0。
LLVM_ABI uint64_t chunkTable(StringRef Name);

} // end namespace NOS

class LLVM_ABI MCSectionNOS final : public MCSection {
  friend class MCContext;

  uint64_t Kind;       // enum nos_chunk_kind
  uint64_t Flags;      // NOS_CHUNK_KEEP
  uint64_t Table;      // 中身を足すイメージの表（enum nos_table_kind）。0 は表でない
  uint64_t EntryBytes; // 記録の並びの塊（UNWIND）の 1 項の大きさ。表の塊は表の種類が決める
  StringRef AttachedName;
  unsigned UniqueID;

  MCSectionNOS(StringRef Name, uint64_t Kind, uint64_t Flags, uint64_t Table,
               uint64_t EntryBytes, StringRef AttachedName, unsigned UniqueID,
               MCSymbol *Begin)
      : MCSection(Name, /*IsText=*/Kind == NOS_CHUNK_CODE,
                  /*IsBss=*/Kind == NOS_CHUNK_ZERO ||
                      Kind == NOS_CHUNK_THREAD_ZERO,
                  Begin),
        Kind(Kind), Flags(Flags), Table(Table), EntryBytes(EntryBytes),
        AttachedName(AttachedName), UniqueID(UniqueID) {}

public:
  uint64_t getChunkKind() const { return Kind; }
  uint64_t getChunkFlags() const { return Flags; }
  uint64_t getTable() const { return Table; }
  uint64_t getEntryBytes() const { return EntryBytes; }
  StringRef getAttachedName() const { return AttachedName; }
  unsigned getUniqueID() const { return UniqueID; }
  bool isUnique() const { return UniqueID != NonUniqueID; }
};

} // end namespace llvm

#endif // LLVM_MC_MCSECTIONNOS_H
