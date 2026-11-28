//===- Partial.cpp --------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 部分リンク（--kind=object）：読んだオブジェクトのセクションを全部、一つの
// .NOS のオブジェクトに並べる。セクションはまとめない（不要セクションの削除と
// グループの単位を最後のリンクまで残す）。
//
// グループで負けたセクションも、同じシンボルを名前にするグループとして残す：
// 最後のリンクでも、先に読んだ同じ名前のグループに負けて捨てられ、負けた
// セクションを指すリロケーションは、部分リンクをしない時と同じに扱われる。
//
// グローバルのシンボルは一つにまとめる。--keep-global と --keep-global-list が
// あれば、一覧に無い定義はローカルにする。未定義のまま残るシンボルの契約の
// 参照（CONTRACT_SYMBOLS）は、出力の番号で書き直す。
//
//===----------------------------------------------------------------------===//

#include "InputFiles.h"
#include "Symbols.h"
#include "Writer.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/MathExtras.h"
#include <cstring>
#include <set>

using namespace llvm;

namespace lld::nos {

namespace {
class PartialWriter {
public:
  explicit PartialWriter(Ctx &ctx) : ctx(ctx) {}
  void run();

private:
  void addSections();
  void addLocals();
  void addGlobals();
  void addGroups();
  void addRelocations();
  void addContracts();
  void write();
  uint32_t sectionNumber(const Section *sec) const {
    return sectionIndex.lookup(sec) + 1;
  }
  void addSymbol(Symbol *s, uint8_t binding);

  Ctx &ctx;
  StringTable strings;
  std::vector<const Section *> sources;
  DenseMap<const Section *, uint32_t> sectionIndex;
  std::vector<nos_section> sections;
  std::vector<nos_symbol> symbols;
  std::vector<nos_relocation> relocations;
  std::vector<nos_group> groups;
  std::vector<nos_contract_symbol> contracts;
  // オブジェクトごとの、グループの出力の番号の始まり。
  DenseMap<const ObjectFile *, uint32_t> groupBase;
};
} // namespace

void PartialWriter::addSections() {
  for (const ObjectFile *f : ctx.objects)
    for (const Section *sec : f->sections) {
      sectionIndex[sec] = sources.size();
      sources.push_back(sec);
    }
  uint32_t groupNext = 0;
  for (const ObjectFile *f : ctx.objects) {
    groupBase[f] = groupNext;
    groupNext += f->groups.size();
  }
  for (const Section *sec : sources) {
    nos_section s = {};
    s.name = strings.add(sec->name);
    s.role = sec->role;
    s.align_shift = sec->alignShift;
    s.flags = sec->flags;
    s.group = sec->group ? groupBase.lookup(sec->file) + sec->group : 0;
    s.parent = sec->parent ? sectionNumber(sec->parent) : 0;
    s.entry_bytes = sec->entryBytes;
    s.priority = sec->priority;
    s.dwarf_part = sec->dwarfPart;
    s.bytes = sec->size;
    sections.push_back(s);
  }
}

void PartialWriter::addSymbol(Symbol *s, uint8_t binding) {
  nos_symbol out = {};
  out.name = strings.add(s->name);
  switch (s->kind) {
  case Symbol::Kind::Defined:
    out.section = sectionNumber(s->section);
    break;
  case Symbol::Kind::Absolute:
    out.section = NOS_SYMBOL_ABSOLUTE;
    break;
  case Symbol::Kind::Undefined:
  case Symbol::Kind::Lazy:
    out.section = NOS_SYMBOL_UNDEFINED;
    break;
  case Symbol::Kind::ArrayFirst:
  case Symbol::Kind::ArrayEnd:
  case Symbol::Kind::TlsBase:
  case Symbol::Kind::ImageBase:
    llvm_unreachable("部分リンクはリンカーの定義を作らない");
  }
  out.value = s->isDefinedHere() ? s->value : 0;
  out.size = s->isDefinedHere() ? s->size : 0;
  out.binding = binding;
  out.type = s->type;
  // 見え方は、定義された GLOBAL と WEAK のシンボルだけが意味を持つ（nos.h の
  // enum nos_visibility の上の注釈）。
  if (binding == NOS_BINDING_LOCAL)
    out.visibility = NOS_VISIBILITY_IMAGE;
  else if (out.section == NOS_SYMBOL_UNDEFINED)
    out.visibility = NOS_VISIBILITY_EXPORTABLE;
  else
    out.visibility = s->visibility;
  s->outputIndex = symbols.size();
  symbols.push_back(out);
}

void PartialWriter::addLocals() {
  for (const ObjectFile *f : ctx.objects)
    for (Symbol *s : f->symbols)
      if (s->local)
        addSymbol(s, NOS_BINDING_LOCAL);
}

// 定義は残す一覧に無ければローカルに。未定義は、WEAK でない参照があれば
// GLOBAL、WEAK の参照だけなら WEAK。参照の無い遅延の定義は書かない。
void PartialWriter::addGlobals() {
  for (Symbol *s : ctx.symtab->symbols()) {
    if (s->isDefinedHere()) {
      bool keep = ctx.arg.keepAllGlobals ||
                  ctx.arg.keepGlobals.count(CachedHashStringRef(s->name));
      addSymbol(s, keep ? s->binding : uint8_t(NOS_BINDING_LOCAL));
    } else if (s->referenced) {
      addSymbol(s, s->strongReference ? NOS_BINDING_GLOBAL : NOS_BINDING_WEAK);
    }
  }
}

void PartialWriter::addGroups() {
  for (const ObjectFile *f : ctx.objects)
    for (const nos_group &g : f->groups)
      groups.push_back({f->symbols[g.symbol]->outputIndex, g.rule});
}

// DECLARATION と BLOB のセクションはアドレスを持たないので、その中の
// シンボルを指すリロケーションはリンクのエラー（nos.h の enum nos_role の下の
// 注釈。その中のリロケーションは、オブジェクトを読む時に拒否した）。
void PartialWriter::addRelocations() {
  for (size_t i = 0; i < sources.size(); i++) {
    sections[i].relocation_first = relocations.size();
    sections[i].relocation_count = sources[i]->relocs.size();
    for (const Reloc &r : sources[i]->relocs) {
      assert(r.sym->outputIndex != noIndex && "参照されたシンボルは書いた");
      const Symbol &s = *r.sym;
      if (s.kind == Symbol::Kind::Defined &&
          (s.section->role == NOS_ROLE_DECLARATION ||
           s.section->role == NOS_ROLE_BLOB))
        error(sources[i]->where(r.offset) + "：リロケーションが " +
              s.describe() + "（" + s.section->name +
              " の中。宣言と BLOB はアドレスを持たない）を指す");
      relocations.push_back({r.offset, r.addend, r.kind, r.sym->outputIndex});
    }
  }
}

// 未定義のまま書いたシンボルの契約の参照。出力の番号の昇順。
void PartialWriter::addContracts() {
  for (const Symbol *s : ctx.symtab->symbols())
    if (s->contract && s->outputIndex != noIndex && !s->isDefinedHere())
      contracts.push_back({s->outputIndex, strings.add(s->contract->provider),
                           s->contract->major, s->contract->since});
  llvm::sort(contracts, [](const nos_contract_symbol &a,
                           const nos_contract_symbol &b) {
    return a.symbol < b.symbol;
  });
}

template <class T>
static void put(std::vector<uint8_t> &out, uint64_t at, const T &x) {
  std::memcpy(out.data() + at, &x, sizeof x);
}

// ファイル：nos_file、nos_slice、スライス（nos_object、機能、テーブルの一覧、
// テーブルの中身、セクションの中身）。
void PartialWriter::write() {
  std::set<uint16_t> all;
  for (const ObjectFile *f : ctx.objects)
    all.insert(f->features.begin(), f->features.end());
  std::vector<uint16_t> features(all.begin(), all.end());

  struct Table {
    uint32_t type, flags, entryBytes;
    const void *data;
    uint64_t bytes;
  };
  ArrayRef<uint8_t> names = strings.data();
  std::vector<Table> tables;
  auto add = [&](uint32_t type, uint32_t flags, uint32_t entryBytes,
                 const void *data, uint64_t bytes) {
    if (bytes)
      tables.push_back({type, flags, entryBytes, data, bytes});
  };
  add(NOS_OBJECT_STRINGS, 0, 0, names.data(), names.size());
  add(NOS_OBJECT_SECTIONS, NOS_TABLE_CRITICAL, sizeof(nos_section),
      sections.data(), sizeof(nos_section) * sections.size());
  add(NOS_OBJECT_SYMBOLS, NOS_TABLE_CRITICAL, sizeof(nos_symbol),
      symbols.data(), sizeof(nos_symbol) * symbols.size());
  add(NOS_OBJECT_RELOCATIONS, NOS_TABLE_CRITICAL, sizeof(nos_relocation),
      relocations.data(), sizeof(nos_relocation) * relocations.size());
  add(NOS_OBJECT_GROUPS, NOS_TABLE_CRITICAL, sizeof(nos_group), groups.data(),
      sizeof(nos_group) * groups.size());
  add(NOS_OBJECT_CONTRACT_SYMBOLS, 0, sizeof(nos_contract_symbol),
      contracts.data(), sizeof(nos_contract_symbol) * contracts.size());

  const uint64_t sliceOffset = sizeof(nos_file) + sizeof(nos_slice);
  uint64_t featuresAt = sizeof(nos_object);
  uint64_t tablesAt = alignTo(featuresAt + 2 * features.size(), 8);
  uint64_t at = tablesAt + sizeof(nos_table) * tables.size();
  std::vector<uint64_t> tableAt;
  for (const Table &t : tables) {
    at = alignTo(at, 8);
    tableAt.push_back(at);
    at += t.bytes;
  }
  for (size_t i = 0; i < sources.size(); i++) {
    if (!sources[i]->hasContent())
      continue;
    at = alignTo(at, 8);
    sections[i].offset = at;
    at += sources[i]->size;
  }
  uint64_t sliceBytes = at;

  std::vector<uint8_t> out(sliceOffset + sliceBytes, 0);
  put(out, 0,
      nos_file{{NOS_MAGIC_BYTES},
               NOS_FORMAT,
               NOS_KIND_OBJECT,
               sizeof(nos_file),
               1,
               sizeof(nos_slice),
               0,
               sizeof(nos_table),
               0,
               sizeof(nos_file),
               0});
  put(out, sizeof(nos_file),
      nos_slice{NOS_MACHINE_X86_64, 0, sliceOffset, sliceBytes, 0});
  uint64_t base = sliceOffset;
  put(out, base,
      nos_object{sizeof(nos_object), uint32_t(tables.size()), sizeof(nos_table),
                 uint32_t(features.size()), featuresAt, tablesAt});
  std::memcpy(out.data() + base + featuresAt, features.data(),
              2 * features.size());
  // セクションの記述は、中身の位置（offset）を入れた後のものを写す。
  for (size_t i = 0; i < tables.size(); i++) {
    const Table &t = tables[i];
    put(out, base + tablesAt + i * sizeof(nos_table),
        nos_table{t.type, t.flags, t.entryBytes, 0, tableAt[i], t.bytes});
    std::memcpy(out.data() + base + tableAt[i], t.data, t.bytes);
  }
  for (size_t i = 0; i < sources.size(); i++)
    if (sources[i]->hasContent() && sources[i]->size)
      std::memcpy(out.data() + base + sections[i].offset,
                  sources[i]->data.data(), sources[i]->size);
  writeFile(ctx.arg.output, out, false);
}

void PartialWriter::run() {
  addSections();
  addLocals();
  addGlobals();
  addGroups();
  addRelocations();
  addContracts();
  if (errorCount())
    return;
  write();
}

void writePartial(Ctx &ctx) { PartialWriter(ctx).run(); }

} // namespace lld::nos
