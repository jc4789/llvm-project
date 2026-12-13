//===- NOSWriter.cpp - Nocturne NOS files ---------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/Object/NOSWriter.h"
#include "common/nos_read.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/MathExtras.h"
#include <cstring>
#include <tuple>

using namespace llvm;
using namespace llvm::object;

NOSRange NOSStringsBuilder::add(StringRef S) {
  if (S.empty())
    return {};
  auto [It, Inserted] = Offsets.try_emplace(S, Bytes.size());
  if (Inserted)
    Bytes.append(S.begin(), S.end());
  return {It->second, S.size()};
}

NOSRange NOSShapesBuilder::add(StringRef Shape) {
  if (Shape.empty())
    return {};
  auto [It, Inserted] = Offsets.try_emplace(Shape, Bytes.size());
  if (Inserted)
    Bytes.append(Shape.begin(), Shape.end());
  return {It->second, Shape.size()};
}

NOSRange NOSNamesBuilder::addRun(ArrayRef<StringRef> Names) {
  if (Names.empty())
    return {};
  std::vector<std::string> Key(Names.begin(), Names.end());
  auto [It, Inserted] = Runs.try_emplace(Key, List.size());
  if (Inserted)
    for (StringRef N : Names) {
      NOSRange S = Strings.add(N);
      List.push_back({S.offset, S.bytes});
    }
  return {It->second, Names.size()};
}

uint64_t NOSNamesBuilder::addOne(StringRef Name) {
  return addRun(ArrayRef<StringRef>(Name)).offset;
}

bool llvm::object::nosTableBefore(const NOSOutTable *A, const NOSOutTable *B) {
  return std::tie(A->kind, A->architecture) <
         std::tie(B->kind, B->architecture);
}

uint64_t llvm::object::nosHeadBytes(uint64_t TableCount) {
  return sizeof(nos_head) + TableCount * sizeof(nos_table);
}

void llvm::object::writeNOSHead(uint8_t *Out, uint64_t Kind, NOSRange Name,
                                ArrayRef<const NOSOutTable *> Tables) {
  nos_head Head = {};
  Head.magic = NOS_MAGIC_U64;
  Head.kind = Kind;
  Head.head_bytes = sizeof(nos_head);
  Head.name = Name.offset;
  Head.name_bytes = Name.bytes;
  Head.tables = sizeof(nos_head);
  Head.table_count = Tables.size();
  Head.table_bytes = sizeof(nos_table);
  std::memcpy(Out, &Head, sizeof Head);
  uint8_t *At = Out + sizeof(nos_head);
  for (const NOSOutTable *T : Tables) {
    nos_table E = {};
    E.kind = T->kind;
    E.architecture = T->architecture;
    E.offset = T->content.empty() ? 0 : T->piece.position;
    E.bytes = T->content.size();
    E.entry_bytes = T->entryBytes;
    const nos_table_rule *Rule = nos_rule_table(T->kind);
    E.flags = Rule && (Rule->flags & NOS_TABLE_RULE_REQUIRED)
                  ? NOS_TABLE_REQUIRED
                  : 0;
    std::memcpy(At, &E, sizeof E);
    At += sizeof E;
  }
}

uint64_t llvm::object::placeNOSFlatTables(std::vector<NOSOutTable *> &Tables) {
  llvm::erase_if(Tables,
                 [](const NOSOutTable *T) { return T->content.empty(); });
  llvm::sort(Tables, nosTableBefore);
  uint64_t At = nosHeadBytes(Tables.size());
  for (NOSOutTable *T : Tables) {
    At = alignTo(At, 8);
    T->piece.position = At;
    At += T->content.size();
  }
  return alignTo(At, 8);
}

std::vector<uint8_t>
llvm::object::writeNOSFlatFile(uint64_t Kind, NOSRange Name,
                               ArrayRef<NOSOutTable *> Tables, uint64_t Bytes) {
  std::vector<uint8_t> Out(Bytes, 0);
  std::vector<const NOSOutTable *> List(Tables.begin(), Tables.end());
  writeNOSHead(Out.data(), Kind, Name, List);
  for (const NOSOutTable *T : Tables)
    std::memcpy(Out.data() + T->piece.position, T->content.data(),
                T->content.size());
  return Out;
}

std::vector<uint8_t>
llvm::object::writeNOSIRObject(StringRef Architecture,
                               ArrayRef<ArrayRef<uint8_t>> Modules) {
  NOSStringsBuilder Strings;
  NOSRange Name = Strings.add(Architecture);
  nos_architecture Arch = {};
  Arch.name = Name.offset;
  Arch.name_bytes = Name.bytes;

  NOSOutTable Architectures(NOS_TABLE_ARCHITECTURES, NOS_NO_INDEX,
                            sizeof(nos_architecture));
  Architectures.add(Arch);
  NOSOutTable IR(NOS_TABLE_OBJECT_IR, NOS_NO_INDEX, sizeof(nos_obj_ir));
  for (size_t I = 0; I < Modules.size(); ++I)
    IR.add(nos_obj_ir{});
  NOSOutTable StringTable(NOS_TABLE_STRINGS, NOS_NO_INDEX, 0);
  StringTable.addBytes(StringRef(Strings.data()));

  // 中身は表の後ろに置く。OBJECT_IR の大きさは位置に依らないので、置いた後に位置を書く
  std::vector<NOSOutTable *> List = {&Architectures, &IR, &StringTable};
  uint64_t At = placeNOSFlatTables(List);
  IR.content.clear();
  for (ArrayRef<uint8_t> M : Modules) {
    At = alignTo(At, 8);
    IR.add(nos_obj_ir{At, M.size()});
    At += M.size();
  }
  std::vector<uint8_t> Out =
      writeNOSFlatFile(NOS_KIND_OBJECT, NOSRange{}, List, alignTo(At, 8));
  auto Entries = reinterpret_cast<const nos_obj_ir *>(IR.content.data());
  for (auto [I, M] : llvm::enumerate(Modules))
    std::memcpy(Out.data() + Entries[I].data_offset, M.data(), M.size());
  return Out;
}
