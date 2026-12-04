//===- Output.cpp ---------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Output.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/FileOutputBuffer.h"

using namespace llvm;

namespace lld::nos {

Span StringsBuilder::add(StringRef s) {
  if (s.empty())
    return {};
  auto [it, inserted] = offsets.try_emplace(s, bytes.size());
  if (inserted)
    bytes.append(s.begin(), s.end());
  return {it->second, s.size()};
}

Span ShapesBuilder::add(StringRef shape) {
  if (shape.empty())
    return {};
  auto [it, inserted] = offsets.try_emplace(shape, bytes.size());
  if (inserted)
    bytes.append(shape.begin(), shape.end());
  return {it->second, shape.size()};
}

Span NamesBuilder::addRun(ArrayRef<StringRef> names) {
  if (names.empty())
    return {};
  std::vector<std::string> key(names.begin(), names.end());
  auto [it, inserted] = runs.try_emplace(key, list.size());
  if (inserted)
    for (StringRef n : names) {
      Span s = strings.add(n);
      list.push_back({s.offset, s.bytes});
    }
  return {it->second, names.size()};
}

uint64_t NamesBuilder::addOne(StringRef name) {
  return addRun(ArrayRef<StringRef>(name)).offset;
}

bool tableBefore(const OutTable *a, const OutTable *b) {
  return std::tie(a->kind, a->architecture) < std::tie(b->kind, b->architecture);
}

uint64_t headBytes(uint64_t tableCount) {
  return sizeof(nos_head) + tableCount * sizeof(nos_table);
}

void writeHead(uint8_t *out, uint64_t kind, Span name,
               ArrayRef<const OutTable *> tables) {
  nos_head head = {};
  head.magic = NOS_MAGIC_U64;
  head.kind = kind;
  head.head_bytes = sizeof(nos_head);
  head.name = name.offset;
  head.name_bytes = name.bytes;
  head.tables = sizeof(nos_head);
  head.table_count = tables.size();
  head.table_bytes = sizeof(nos_table);
  std::memcpy(out, &head, sizeof head);
  uint8_t *at = out + sizeof(nos_head);
  for (const OutTable *t : tables) {
    nos_table e = {};
    e.kind = t->kind;
    e.architecture = t->architecture;
    e.offset = t->content.empty() ? 0 : t->piece.position;
    e.bytes = t->content.size();
    e.entry_bytes = t->entryBytes;
    const nos_table_rule *rule = nos_rule_table(t->kind);
    e.flags = rule && (rule->flags & NOS_TABLE_RULE_REQUIRED) ? NOS_TABLE_REQUIRED : 0;
    std::memcpy(at, &e, sizeof e);
    at += sizeof e;
  }
}

uint64_t placeFlatTables(std::vector<OutTable *> &tables) {
  llvm::erase_if(tables, [](const OutTable *t) { return t->content.empty(); });
  llvm::sort(tables, tableBefore);
  uint64_t at = headBytes(tables.size());
  for (OutTable *t : tables) {
    at = alignUp(at, 8);
    t->piece.position = at;
    at += t->content.size();
  }
  return alignUp(at, 8);
}

std::vector<uint8_t> writeFlatFile(uint64_t kind, Span name,
                                   ArrayRef<OutTable *> tables, uint64_t bytes) {
  std::vector<uint8_t> out(bytes, 0);
  std::vector<const OutTable *> list(tables.begin(), tables.end());
  writeHead(out.data(), kind, name, list);
  for (const OutTable *t : tables)
    std::memcpy(out.data() + t->piece.position, t->content.data(), t->content.size());
  return out;
}

bool verifyOutput(ArrayRef<uint8_t> buf, StringRef what) {
  nos_file f;
  nos_fault fault = nos_read(buf.data(), buf.size(), &f);
  if (fault.status == NOS_OK)
    return true;
  error("リンカーの誤り：書いた " + what + " が、読み手（common/nos_read.h）を通らない：" +
        object::describeNOSFault(fault));
  return false;
}

void writeFile(StringRef path, ArrayRef<uint8_t> buf) {
  Expected<std::unique_ptr<FileOutputBuffer>> out =
      FileOutputBuffer::create(path, buf.size());
  if (!out) {
    error(path + "：書けない：" + toString(out.takeError()));
    return;
  }
  std::memcpy((*out)->getBufferStart(), buf.data(), buf.size());
  if (Error e = (*out)->commit())
    error(path + "：書けない：" + toString(std::move(e)));
}

} // namespace lld::nos
