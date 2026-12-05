//===- lib/MC/MCSectionNOS.cpp - .NOS Machine Code Sections ---------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 塊の種類と表の名前は、読み手（common/nos_read.h）の語彙の表から引く。種類を
// 足す時は、その表に項を足すだけで、ここは変わらない。
//
//===----------------------------------------------------------------------===//

#include "llvm/MC/MCSectionNOS.h"
#include "common/nos_read.h"
#include "llvm/ADT/StringExtras.h"

using namespace llvm;

std::string NOS::chunkKindName(uint64_t Kind) {
  const nos_chunk_rule *Rule = nos_rule_chunk(Kind);
  return Rule ? StringRef(Rule->name).lower() : std::string();
}

uint64_t NOS::chunkKind(StringRef Name) {
  // 種類の番号は 1 から隙間なく並ぶ（common/nos.h）。
  for (uint64_t Kind = 1; const nos_chunk_rule *Rule = nos_rule_chunk(Kind);
       ++Kind)
    if (StringRef(Rule->name).lower() == Name)
      return Kind;
  return 0;
}

std::string NOS::tableName(uint64_t Table) {
  const nos_table_rule *Rule = nos_rule_table(Table);
  return Rule ? StringRef(Rule->name).lower() : std::string();
}

uint64_t NOS::chunkTable(StringRef Name) {
  uint64_t Count;
  const nos_table_rule *Rules = nos_table_rules(&Count);
  for (const nos_table_rule &Rule : ArrayRef(Rules, Count))
    if ((Rule.flags & NOS_TABLE_RULE_CHUNK) &&
        StringRef(Rule.name).lower() == Name)
      return Rule.kind;
  return 0;
}
