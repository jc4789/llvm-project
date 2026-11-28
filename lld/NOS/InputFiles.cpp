//===- InputFiles.cpp -----------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "InputFiles.h"
#include "Symbols.h"
#include "Unwind.h"
#include "lld/Common/CommonLinkerContext.h"
#include "lld/Common/ErrorHandler.h"
#include "lld/Common/Memory.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringExtras.h"
#include <algorithm>
#include <cstring>

using namespace llvm;

namespace lld::nos {

static const uint8_t nosMagic[8] = {NOS_MAGIC_BYTES};

// [offset, offset + bytes) が [0, limit) に収まるか。
static bool within(uint64_t offset, uint64_t bytes, uint64_t limit) {
  return bytes <= limit && offset <= limit - bytes;
}

// stride の大きさの要素の知る分を読み、知る大きさに足りない後ろは 0 にする
// （拡張の規則）。範囲は呼ぶ側が確かめた。
template <class T>
static T readEntry(ArrayRef<uint8_t> data, uint64_t offset, uint64_t stride) {
  T out;
  std::memset(&out, 0, sizeof out);
  std::memcpy(&out, data.data() + offset,
              std::min<uint64_t>(stride, sizeof out));
  return out;
}

std::optional<uint32_t> nosKind(ArrayRef<uint8_t> file) {
  if (file.size() < NOS_MIN_FILE || std::memcmp(file.data(), nosMagic, 8))
    return std::nullopt;
  return readEntry<nos_file>(file, 0, NOS_MIN_FILE).kind;
}

namespace {
// 種類ごとのテーブルの規則（common/nos_read.c の struct nos_table_rule と同じ
// 規則）。オブジェクト、アーカイブ、コンテナの知っているテーブルは、どれも
// DETACHED でない。
struct TableRule {
  bool known = false;
  // エントリーの最初の大きさ。0 はエントリーに分けない byte 列。
  uint32_t minBytes = 0;
  // CRITICAL であるべきか。
  bool critical = false;
  // エントリーは一つだけ。
  bool one = false;
  // 種類は知っているが中身を読まない（リンクの入力のイメージの、エクスポートの
  // ほかのテーブル）：CRITICAL でも受け、中身を確かめない。
  bool skip = false;
};

// テーブルの一覧を読む。テーブルのオフセットは base（コンテナのテーブルなら
// ファイル、スライスのテーブルならスライス）の先頭から数え、中身は base の中。
struct TableList {
  ArrayRef<uint8_t> base;
  uint32_t count, stride;
  uint64_t offset;
  function_ref<TableRule(uint32_t)> rule;
  function_ref<bool(const Twine &)> fail;

  bool read(MutableArrayRef<TableRef> out) const;
};
} // namespace

bool TableList::read(MutableArrayRef<TableRef> out) const {
  if (!count)
    return true;
  if (stride < NOS_MIN_TABLE || stride % 8 || offset % 8 ||
      !within(offset, uint64_t(count) * stride, base.size()))
    return fail("テーブルの一覧が範囲の外");
  for (uint32_t i = 0; i < count; i++) {
    auto t = readEntry<nos_table>(base, offset + uint64_t(i) * stride, stride);
    std::string which = ("テーブル（種類 " + Twine(t.type) + "）").str();
    if (t.offset % 8 || !within(t.offset, t.bytes, base.size()))
      return fail(which + "が範囲の外");
    TableRule r = rule(t.type);
    if (r.skip)
      continue;
    if (t.type >= out.size())
      r = TableRule{};
    if (!r.known || (t.flags & 0xFFFCu)) {
      if (t.flags & NOS_TABLE_CRITICAL)
        return fail("知らない CRITICAL の" + which);
      continue;
    }
    if ((t.flags & NOS_TABLE_DETACHED) ||
        bool(t.flags & NOS_TABLE_CRITICAL) != r.critical)
      return fail(which + "の CRITICAL か DETACHED が種類に合わない");
    bool sizeOk = r.minBytes
                      ? t.entry_bytes >= r.minBytes && !(t.entry_bytes % 8) &&
                            !(t.bytes % t.entry_bytes)
                      : t.entry_bytes == 0;
    if (!sizeOk)
      return fail(which + "のエントリーの大きさが合わない");
    TableRef &ref = out[t.type];
    if (ref.present)
      return fail("同じ種類のテーブルが二つ（種類 " + Twine(t.type) + "）");
    ref = {t.type, t.flags, t.entry_bytes, t.offset, t.bytes, true};
    if (r.one && ref.count() != 1)
      return fail(which + "のエントリーが一つでない");
  }
  return true;
}

static TableRule fileTableRule(uint32_t type) {
  switch (type) {
  case NOS_FILE_STRINGS:
  case NOS_FILE_ICON_DATA:
    return {true, 0, false, false};
  case NOS_FILE_PROGRAM:
    return {true, NOS_MIN_PROGRAM, false, true};
  case NOS_FILE_PROGRAM_NAMES:
    return {true, NOS_MIN_PROGRAM_NAME, false, false};
  case NOS_FILE_OPENS:
    return {true, NOS_MIN_OPENS, false, false};
  case NOS_FILE_RUN:
    return {true, NOS_MIN_RUN, true, true};
  case NOS_FILE_ICONS:
    return {true, NOS_MIN_ICON, false, false};
  case NOS_FILE_ICON_FRAMES:
    return {true, NOS_MIN_ICON_FRAME, false, false};
  case NOS_FILE_DRIVER_MANIFEST:
    return {true, NOS_MIN_DRIVER_MANIFEST, true, true};
  }
  return {};
}

namespace {
// コンテナのヘッダー、スライスの配列、コンテナのテーブルを確かめ
// （common/nos_read.c の nos_file_open と同じ規則）、一つのスライスを返す。
// オブジェクトとアーカイブはスライスが一つ。kind が 0 なら、リンクの入力の
// イメージ（PROGRAM、LIBRARY、KERNEL）で、x86-64 の最初のスライスを選ぶ。
struct SliceOpener {
  ArrayRef<uint8_t> file;
  uint32_t kind;
  function_ref<bool(const Twine &)> fail;

  struct Opened {
    ArrayRef<uint8_t> slice;
    uint64_t head;
    uint32_t kind;
  };
  std::optional<Opened> open() const;
};
} // namespace

static bool isInputImageKind(uint32_t kind) {
  return kind == NOS_KIND_PROGRAM || kind == NOS_KIND_LIBRARY ||
         kind == NOS_KIND_KERNEL;
}

std::optional<SliceOpener::Opened> SliceOpener::open() const {
  if (file.size() < NOS_MIN_FILE || std::memcmp(file.data(), nosMagic, 8)) {
    fail(".NOS のファイルではない");
    return std::nullopt;
  }
  auto h = readEntry<nos_file>(file, 0, NOS_MIN_FILE);
  if (h.head_bytes < NOS_MIN_FILE || h.head_bytes > file.size() ||
      h.format != NOS_FORMAT) {
    fail("形式の番号かヘッダーの大きさを知らない");
    return std::nullopt;
  }
  bool image = kind == 0;
  if (image ? !isInputImageKind(h.kind) : h.kind != kind) {
    fail(image ? "リンクの入力になるイメージ（プログラム、ライブラリー、"
                 "カーネル）ではない"
         : kind == NOS_KIND_OBJECT ? "オブジェクトではない"
                                   : "アーカイブではない");
    return std::nullopt;
  }
  if ((image ? h.slice_count == 0 : h.slice_count != 1) ||
      h.slice_bytes < NOS_MIN_SLICE || h.slice_bytes % 8 || h.slices % 8 ||
      !within(h.slices, uint64_t(h.slice_count) * h.slice_bytes,
              file.size())) {
    fail(image ? "スライスの配列が壊れているか、スライスが無い"
               : "スライスの配列が壊れている（オブジェクトとアーカイブの"
                 "スライスは一つ）");
    return std::nullopt;
  }
  // コンテナのテーブル（プログラムの宣言とアイコン）は使わないが、読み込み側と
  // 同じ規則で確かめる。
  TableRef fileTables[NOS_FILE_DRIVER_MANIFEST + 1];
  if (!TableList{file, h.table_count, h.table_bytes, h.tables, fileTableRule,
                 fail}
           .read(fileTables))
    return std::nullopt;
  if (fileTables[NOS_FILE_RUN].present && h.kind != NOS_KIND_PROGRAM) {
    fail("RUN はプログラムだけが持つ");
    return std::nullopt;
  }
  for (uint32_t i = 0; i < h.slice_count; i++) {
    auto s = readEntry<nos_slice>(file, h.slices + uint64_t(i) * h.slice_bytes,
                                  h.slice_bytes);
    if (s.machine != NOS_MACHINE_X86_64)
      continue;
    if (!within(s.offset, s.bytes, file.size()) || s.head % 8 ||
        !within(s.head, 8, s.bytes)) {
      fail("スライスの範囲がファイルの外");
      return std::nullopt;
    }
    return Opened{file.slice(s.offset, s.bytes), s.head, h.kind};
  }
  fail("x86-64 のスライスが無い");
  return std::nullopt;
}

// テーブルの中の NUL 終端の名前。範囲外か NUL が無ければ std::nullopt。
static std::optional<StringRef> tableString(StringRef strings,
                                            uint32_t offset) {
  if (offset >= strings.size())
    return std::nullopt;
  size_t end = strings.find('\0', offset);
  if (end == StringRef::npos)
    return std::nullopt;
  return strings.slice(offset, end);
}

static StringRef tableBytes(ArrayRef<uint8_t> slice, const TableRef &t) {
  if (!t.present)
    return {};
  return toStringRef(slice.slice(t.offset, t.bytes));
}

//===----------------------------------------------------------------------===//
// オブジェクト
//===----------------------------------------------------------------------===//

bool ObjectFile::fail(const Twine &why) const {
  error(name + ": " + why);
  return false;
}

static TableRule objectTableRule(uint32_t type) {
  switch (type) {
  case NOS_OBJECT_STRINGS:
    return {true, 0, false, false};
  case NOS_OBJECT_SECTIONS:
    return {true, NOS_MIN_SECTION, true, false};
  case NOS_OBJECT_SYMBOLS:
    return {true, NOS_MIN_SYMBOL, true, false};
  case NOS_OBJECT_RELOCATIONS:
    return {true, NOS_MIN_RELOCATION, true, false};
  case NOS_OBJECT_GROUPS:
    return {true, NOS_MIN_GROUP, true, false};
  case NOS_OBJECT_CONTRACT_SYMBOLS:
    return {true, NOS_MIN_CONTRACT_SYMBOL, false, false};
  }
  return {};
}

bool ObjectFile::readTables() {
  auto failFn = [&](const Twine &why) { return fail(why); };
  auto opened = SliceOpener{file, NOS_KIND_OBJECT, failFn}.open();
  if (!opened)
    return false;
  slice = opened->slice;
  uint64_t head = opened->head;
  uint32_t headBytes = readEntry<uint32_t>(slice, head, 4);
  if (headBytes < NOS_MIN_OBJECT || !within(head, headBytes, slice.size()))
    return fail("オブジェクトのヘッダーの大きさが合わない");
  auto h = readEntry<nos_object>(slice, head, headBytes);
  if (h.features % 2 ||
      !within(h.features, 2ull * h.feature_count, slice.size()))
    return fail("機能の配列がスライスの外");
  for (uint32_t i = 0; i < h.feature_count; i++) {
    uint16_t f = readEntry<uint16_t>(slice, h.features + 2ull * i, 2);
    if (i && f <= features.back())
      return fail("機能の配列が昇順でない");
    features.push_back(f);
  }
  TableRef tables[NOS_OBJECT_CONTRACT_SYMBOLS + 1];
  if (!TableList{slice, h.table_count, h.table_bytes, h.tables, objectTableRule,
                 failFn}
           .read(tables))
    return false;
  if ((tables[NOS_OBJECT_SECTIONS].present ||
       tables[NOS_OBJECT_SYMBOLS].present ||
       tables[NOS_OBJECT_CONTRACT_SYMBOLS].present) &&
      !tables[NOS_OBJECT_STRINGS].present)
    return fail("SECTIONS、SYMBOLS か CONTRACT_SYMBOLS があり、STRINGS がない");
  strings = tables[NOS_OBJECT_STRINGS];
  sectionTable = tables[NOS_OBJECT_SECTIONS];
  symbolTable = tables[NOS_OBJECT_SYMBOLS];
  relocationTable = tables[NOS_OBJECT_RELOCATIONS];
  groupTable = tables[NOS_OBJECT_GROUPS];
  contractTable = tables[NOS_OBJECT_CONTRACT_SYMBOLS];
  return true;
}

StringRef ObjectFile::symbolName(uint32_t index) const {
  return *tableString(tableBytes(slice, strings), rawSymbols[index].name);
}

// シンボルの記述を確かめる（セクションの役割との照合は load で）。
bool ObjectFile::checkSymbols() {
  StringRef names = tableBytes(slice, strings);
  uint64_t sectionCount = sectionTable.count();
  for (uint64_t i = 0, n = symbolTable.count(); i < n; i++) {
    auto s = readEntry<nos_symbol>(
        slice, symbolTable.offset + i * symbolTable.entryBytes,
        symbolTable.entryBytes);
    std::string which = ("シンボル " + Twine(i)).str();
    if (!tableString(names, s.name))
      return fail(which + " の名前が STRINGS の外");
    if (s.binding < NOS_BINDING_LOCAL || s.binding > NOS_BINDING_WEAK ||
        s.type > NOS_SYMBOL_FILE || s.visibility < NOS_VISIBILITY_IMAGE ||
        s.visibility > NOS_VISIBILITY_EXPORTABLE || s.flags)
      return fail(which + " の binding、type、visibility、flags を知らない");
    if (s.section != NOS_SYMBOL_UNDEFINED && s.section != NOS_SYMBOL_ABSOLUTE &&
        s.section > sectionCount)
      return fail(which + " のセクションの番号が範囲の外");
    bool global = s.binding != NOS_BINDING_LOCAL;
    if (!global && s.section == NOS_SYMBOL_UNDEFINED)
      return fail(which + " はローカルで未定義");
    if (global && (s.type == NOS_SYMBOL_SECTION || s.type == NOS_SYMBOL_FILE))
      return fail(which + " はグローバルの SECTION か FILE");
    if (s.type == NOS_SYMBOL_FILE && s.section != NOS_SYMBOL_ABSOLUTE)
      return fail(which + " は FILE で、セクションが ABSOLUTE でない");
    if (s.type == NOS_SYMBOL_SECTION &&
        (s.section == NOS_SYMBOL_UNDEFINED || s.section == NOS_SYMBOL_ABSOLUTE))
      return fail(which + " は SECTION で、セクションの中にない");
    rawSymbols.push_back(s);
  }
  return true;
}

// 契約の宣言への参照：symbol の昇順で、未定義のシンボルを指し、プロバイダーの
// 名前が空でない。
bool ObjectFile::checkContracts() {
  StringRef names = tableBytes(slice, strings);
  for (uint64_t i = 0, n = contractTable.count(); i < n; i++) {
    auto c = readEntry<nos_contract_symbol>(
        slice, contractTable.offset + i * contractTable.entryBytes,
        contractTable.entryBytes);
    std::string which = ("契約の参照 " + Twine(i)).str();
    if (c.symbol >= rawSymbols.size() ||
        (!contracts.empty() && contracts.back().symbol >= c.symbol))
      return fail(which + " のシンボルの番号が範囲の外か昇順でない");
    if (rawSymbols[c.symbol].section != NOS_SYMBOL_UNDEFINED)
      return fail(which + " のシンボル " + symbolName(c.symbol) +
                  " が未定義でない");
    std::optional<StringRef> provider = tableString(names, c.provider);
    if (!provider || provider->empty())
      return fail(which + " のプロバイダーの名前が STRINGS の外か空");
    contracts.push_back(c);
  }
  return true;
}

bool ObjectFile::open() {
  if (!readTables() || !checkSymbols() || !checkContracts())
    return false;
  for (uint64_t i = 0, n = groupTable.count(); i < n; i++) {
    auto g = readEntry<nos_group>(slice,
                                  groupTable.offset + i * groupTable.entryBytes,
                                  groupTable.entryBytes);
    if (g.symbol >= rawSymbols.size() || g.rule != NOS_GROUP_FIRST)
      return fail("グループ " + Twine(i) + " のシンボルか規則を知らない");
    if (rawSymbols[g.symbol].section == NOS_SYMBOL_UNDEFINED)
      return fail("グループ " + Twine(i) + " を名づけるシンボル " +
                  symbolName(g.symbol) + " が定義されていない");
    groups.push_back(g);
  }
  return true;
}

std::vector<StringRef> ObjectFile::definedNames() const {
  std::vector<StringRef> out;
  for (uint32_t i = 0; i < rawSymbols.size(); i++)
    if (rawSymbols[i].binding != NOS_BINDING_LOCAL &&
        rawSymbols[i].section != NOS_SYMBOL_UNDEFINED)
      out.push_back(symbolName(i));
  return out;
}

namespace {
// セクションの記述の検査。
struct SectionCheck {
  const nos_section &s;
  uint64_t sliceBytes, sectionCount, groupCount, relocationCount;

  // 問題があれば理由の文。
  const char *problem() const;
};
} // namespace

const char *SectionCheck::problem() const {
  if (s.role < NOS_ROLE_CODE || s.role > NOS_ROLE_STACK_SIZES)
    return "役割を知らない";
  if (s.align_shift > 30)
    return "アラインメントが 1 GiB を超える";
  if (s.flags & 0xFFF8u)
    return "flags に知らない bit がある";
  if ((s.flags & NOS_SECTION_STRINGS) && !(s.flags & NOS_SECTION_MERGE))
    return "STRINGS で MERGE でない";
  if ((s.flags & NOS_SECTION_MERGE) &&
      (!s.entry_bytes || s.bytes % s.entry_bytes))
    return "MERGE の要素の大きさが合わない";
  if (s.group > groupCount || s.parent > sectionCount)
    return "グループか親の番号が範囲の外";
  if (s.role == NOS_ROLE_DEBUG
          ? s.dwarf_part < NOS_DWARF_INFO || s.dwarf_part > NOS_DWARF_PUBTYPES
          : s.dwarf_part != 0)
    return "DWARF の部分を知らない（DEBUG の他は 0）";
  bool zero = s.role == NOS_ROLE_ZERO || s.role == NOS_ROLE_TLS_ZERO;
  if (zero ? s.offset != 0 : !within(s.offset, s.bytes, sliceBytes))
    return "中身がスライスの外（ZERO と TLS_ZERO は中身を持たない）";
  if (s.relocation_count &&
      (zero || s.role == NOS_ROLE_DECLARATION || s.role == NOS_ROLE_BLOB))
    return "ZERO、TLS_ZERO、DECLARATION、BLOB のセクションはリロケーションを"
           "持たない";
  if (!within(s.relocation_first, s.relocation_count, relocationCount))
    return "リロケーションの範囲が RELOCATIONS の外";
  return nullptr;
}

bool ObjectFile::readSections() {
  StringRef names = tableBytes(slice, strings);
  uint64_t n = sectionTable.count();
  std::vector<nos_section> &raw = rawSections;
  for (uint64_t i = 0; i < n; i++) {
    auto s = readEntry<nos_section>(
        slice, sectionTable.offset + i * sectionTable.entryBytes,
        sectionTable.entryBytes);
    std::optional<StringRef> secName = tableString(names, s.name);
    const char *why = secName ? SectionCheck{s, slice.size(), n, groups.size(),
                                             relocationTable.count()}
                                    .problem()
                              : "名前が STRINGS の外";
    if (why)
      return fail("セクション " + Twine(i) + "：" + why);
    if (s.role == NOS_ROLE_DECLARATION && *secName != NOS_SECTION_REQUIRES &&
        *secName != NOS_SECTION_PROVIDES && *secName != NOS_SECTION_DRIVER &&
        *secName != NOS_SECTION_RULES && *secName != NOS_SECTION_KERNEL)
      return fail("宣言のセクション " + *secName +
                  " を知らない（nos.requires、nos.provides、nos.driver、"
                  "nos.rules、nos.kernel だけ）");
    auto *sec = make<Section>();
    sec->file = this;
    sec->index = i;
    sec->name = *secName;
    sec->role = s.role;
    sec->alignShift = s.align_shift;
    sec->flags = s.flags;
    sec->entryBytes = s.entry_bytes;
    sec->priority = s.priority;
    sec->dwarfPart = s.dwarf_part;
    sec->group = s.group;
    sec->size = s.bytes;
    if (sec->hasContent())
      sec->data = slice.slice(s.offset, s.bytes);
    sections.push_back(sec);
    raw.push_back(s);
  }
  for (uint64_t i = 0; i < n; i++) {
    if (raw[i].parent == i + 1)
      return fail("セクション " + Twine(i) + " が自分を親にしている");
    if (raw[i].parent) {
      sections[i]->parent = sections[raw[i].parent - 1];
      sections[raw[i].parent - 1]->children.push_back(sections[i]);
    }
  }
  return true;
}

// x86-64 のリロケーションが書く byte の数。知らない種類は 0。
static unsigned relocationWidth(uint32_t kind) {
  switch (kind) {
  case NOS_X86_64_ABS64:
  case NOS_X86_64_PC64:
  case NOS_X86_64_TLS_OFFSET64:
  case NOS_X86_64_SECTION64:
    return 8;
  case NOS_X86_64_ABS32:
  case NOS_X86_64_ABS32S:
  case NOS_X86_64_PC32:
  case NOS_X86_64_BRANCH32:
  case NOS_X86_64_SLOT32:
  case NOS_X86_64_SLOT32_LOAD:
  case NOS_X86_64_SLOT32_BRANCH:
  case NOS_X86_64_TP32:
  case NOS_X86_64_TP_SLOT32:
  case NOS_X86_64_TLS_DESCRIPTOR32:
  case NOS_X86_64_TLS_OFFSET32:
  case NOS_X86_64_SECTION32:
    return 4;
  case NOS_X86_64_TLS_CALL:
    return 2; // call [rax] の 2 byte
  }
  return 0;
}

// symbols（addSymbols が作る）を指すので、addSymbols の後に読む。
bool ObjectFile::readRelocations(Section *sec, const nos_section &raw) {
  sec->relocs.reserve(raw.relocation_count);
  for (uint64_t i = 0; i < raw.relocation_count; i++) {
    uint64_t at = relocationTable.offset +
                  (raw.relocation_first + i) * relocationTable.entryBytes;
    auto r = readEntry<nos_relocation>(slice, at, relocationTable.entryBytes);
    unsigned width = relocationWidth(r.kind);
    if (!width)
      return fail(sec->where(r.offset) + "：リロケーションの種類 " +
                  Twine(r.kind) + " を知らない");
    if (!within(r.offset, width, sec->size))
      return fail(sec->where(r.offset) + "：リロケーションがセクションの外");
    if (r.symbol >= rawSymbols.size() ||
        rawSymbols[r.symbol].type == NOS_SYMBOL_FILE)
      return fail(sec->where(r.offset) +
                  "：リロケーションのシンボルの番号が範囲の外か FILE");
    if (sec->role == NOS_ROLE_STACK_SIZES && r.kind != NOS_X86_64_ABS64)
      return fail(sec->where(r.offset) +
                  "：フレームの記録のリロケーションが ABS64 でない");
    sec->relocs.push_back({r.offset, r.addend, r.kind, symbols[r.symbol]});
  }
  llvm::stable_sort(sec->relocs, [](const Reloc &a, const Reloc &b) {
    return a.offset < b.offset;
  });
  return true;
}

// 同じシンボルのグループは、最初に読んだものが残る（NOS_GROUP_FIRST）。GLOBAL
// と WEAK のシンボルは名前で同じシンボルになる。LOCAL のシンボルはファイルの
// 中だけのものなので、LOCAL のシンボルが名づけるグループは同じファイルの中で
// だけ選ぶ（部分リンクで LOCAL にしたグループは、ほかのファイルの同じ名前の
// グループと競わない）。負けたグループのセクションと、その子孫は捨てる。
void ObjectFile::resolveGroups(Ctx &ctx) {
  groupDiscarded.assign(groups.size(), false);
  llvm::SmallDenseSet<uint32_t, 4> localKeys;
  for (size_t i = 0; i < groups.size(); i++) {
    uint32_t key = groups[i].symbol;
    groupDiscarded[i] =
        rawSymbols[key].binding == NOS_BINDING_LOCAL
            ? !localKeys.insert(key).second
            : !ctx.groupOwners
                   .try_emplace(CachedHashStringRef(symbolName(key)), this)
                   .second;
  }
  for (Section *sec : sections)
    sec->discarded = sec->group && groupDiscarded[sec->group - 1];
  // 親が捨てられた子を捨てる。一回りごとに捨てるセクションが増えるか、止まる。
  for (bool changed = true; changed;) {
    changed = false;
    for (Section *sec : sections)
      if (!sec->discarded && sec->parent && sec->parent->discarded) {
        sec->discarded = true;
        changed = true;
      }
  }
}

void ObjectFile::addSymbols(Ctx &ctx) {
  symbols.resize(rawSymbols.size());
  for (uint32_t i = 0; i < rawSymbols.size(); i++) {
    const nos_symbol &r = rawSymbols[i];
    Section *sec =
        r.section == NOS_SYMBOL_UNDEFINED || r.section == NOS_SYMBOL_ABSOLUTE
            ? nullptr
            : sections[r.section - 1];
    if (r.binding == NOS_BINDING_LOCAL) {
      auto *s = make<Symbol>();
      s->name = symbolName(i);
      s->local = true;
      s->kind = sec ? Symbol::Kind::Defined : Symbol::Kind::Absolute;
      s->binding = r.binding;
      s->type = r.type;
      s->visibility = r.visibility;
      s->file = this;
      s->section = sec;
      s->value = r.value;
      s->size = r.size;
      symbols[i] = s;
      continue;
    }
    Symbol *s = ctx.symtab->insert(symbolName(i));
    bool weak = r.binding == NOS_BINDING_WEAK;
    if (r.section == NOS_SYMBOL_UNDEFINED || (sec && sec->discarded))
      ctx.symtab->reference(s, weak, r.type);
    else
      ctx.symtab->define(s, this, sec, r.value, r.size, r.binding, r.type,
                         r.visibility);
    symbols[i] = s;
  }
  // 契約の参照は、表のシンボルに付ける。同じ名前を参照するオブジェクトの間で
  // 食い違えば、ヘッダーの版の違う翻訳単位が混ざっている。
  StringRef names = tableBytes(slice, strings);
  for (const nos_contract_symbol &c : contracts) {
    Symbol *s = symbols[c.symbol];
    StringRef provider = *tableString(names, c.provider);
    if (!s->contract) {
      s->contract = make<ContractReference>(
          ContractReference{provider, c.major, c.since, this});
      continue;
    }
    const ContractReference &old = *s->contract;
    if (old.provider != provider || old.major != c.major ||
        old.since != c.since)
      error(s->name + " の契約の参照が食い違う：" + old.provider + " " +
            Twine(old.major) + "." + Twine(old.since) + " と " + provider +
            " " + Twine(c.major) + "." + Twine(c.since) + "\n>>> " +
            old.file->name + "\n>>> " + name);
  }
}

// シンボルとセクションの役割の照合。
static const char *symbolSectionProblem(const nos_symbol &r,
                                        const Section *sec) {
  if (!sec)
    return r.type == NOS_SYMBOL_TLS && r.section == NOS_SYMBOL_ABSOLUTE
               ? "TLS のシンボルが ABSOLUTE"
               : nullptr;
  if (r.value > sec->size)
    return "値がセクションの外";
  return r.type == NOS_SYMBOL_TLS && !sec->isTls()
             ? "TLS のシンボルが TLS のセクションの外"
             : nullptr;
}

bool ObjectFile::load(Ctx &ctx) {
  loaded = true;
  if (!readSections())
    return false;
  for (uint32_t i = 0; i < rawSymbols.size(); i++) {
    const nos_symbol &r = rawSymbols[i];
    Section *sec =
        r.section == NOS_SYMBOL_UNDEFINED || r.section == NOS_SYMBOL_ABSOLUTE
            ? nullptr
            : sections[r.section - 1];
    if (const char *why = symbolSectionProblem(r, sec))
      return fail("シンボル " + symbolName(i) + "：" + why);
  }
  resolveGroups(ctx);
  addSymbols(ctx);
  for (size_t i = 0; i < sections.size(); i++)
    if (!readRelocations(sections[i], rawSections[i]))
      return false;
  rawSections.clear();
  bool usesDescriptors = false;
  for (Section *sec : sections) {
    for (const Reloc &r : sec->relocs)
      usesDescriptors |= r.kind == NOS_X86_64_TLS_DESCRIPTOR32;
    if (sec->role == NOS_ROLE_UNWIND && !sec->discarded &&
        !(sec->unwind = parseUnwind(*sec)))
      return false;
    if (!sec->discarded && isCIdentifier(sec->name) &&
        (sec->role == NOS_ROLE_CODE || sec->role == NOS_ROLE_CONSTANT ||
         sec->role == NOS_ROLE_DATA || sec->role == NOS_ROLE_ZERO)) {
      NamedArray *&array = ctx.arrays[CachedHashStringRef(sec->name)];
      if (!array) {
        array = make<NamedArray>();
        array->name = sec->name;
      }
      array->sections.push_back(sec);
      sec->array = array;
    }
  }
  // ライブラリーの TLS のディスクリプターの 1 語目は解決の関数：中核の
  // ライブラリーのエクスポートをインポートする。
  if (usesDescriptors && ctx.arg.kind == OutputKind::Library &&
      !ctx.tlsResolver) {
    ctx.tlsResolver = ctx.symtab->insert(NOS_TLS_RESOLVER);
    ctx.symtab->reference(ctx.tlsResolver, false, NOS_SYMBOL_NONE);
  }
  return true;
}

//===----------------------------------------------------------------------===//
// アーカイブ
//===----------------------------------------------------------------------===//

bool ArchiveFile::fail(const Twine &why) const {
  error(name + ": " + why);
  return false;
}

static TableRule archiveTableRule(uint32_t type) {
  switch (type) {
  case NOS_ARCHIVE_STRINGS:
    return {true, 0, false, false};
  case NOS_ARCHIVE_MEMBERS:
    return {true, NOS_MIN_MEMBER, true, false};
  case NOS_ARCHIVE_SYMBOLS:
    return {true, NOS_MIN_ARCHIVE_SYMBOL, true, false};
  }
  return {};
}

bool ArchiveFile::open(Ctx &ctx) {
  auto failFn = [&](const Twine &why) { return fail(why); };
  auto opened = SliceOpener{file, NOS_KIND_ARCHIVE, failFn}.open();
  if (!opened)
    return false;
  slice = opened->slice;
  uint64_t head = opened->head;
  uint32_t headBytes = readEntry<uint32_t>(slice, head, 4);
  if (headBytes < NOS_MIN_ARCHIVE || !within(head, headBytes, slice.size()))
    return fail("アーカイブのヘッダーの大きさが合わない");
  auto h = readEntry<nos_archive>(slice, head, headBytes);
  TableRef tables[NOS_ARCHIVE_SYMBOLS + 1];
  if (!TableList{slice, h.table_count, h.table_bytes, h.tables,
                 archiveTableRule, failFn}
           .read(tables))
    return false;
  strings = tableBytes(slice, tables[NOS_ARCHIVE_STRINGS]);
  const TableRef &m = tables[NOS_ARCHIVE_MEMBERS];
  for (uint64_t i = 0; i < m.count(); i++) {
    auto e =
        readEntry<nos_member>(slice, m.offset + i * m.entryBytes, m.entryBytes);
    if (!tableString(strings, e.name) || e.kind < NOS_MEMBER_OBJECT ||
        e.kind > NOS_MEMBER_DATA || e.offset % 8 ||
        !within(e.offset, e.bytes, slice.size()))
      return fail("メンバー " + Twine(i) + " の名前、種類、範囲が壊れている");
    members.push_back(e);
  }
  extracted.assign(members.size(), false);
  // インデックスは名前の byte の昇順で、同じ名前は一つ（読み込み側の
  // nos_archive_find が二分探索する）。
  const TableRef &sy = tables[NOS_ARCHIVE_SYMBOLS];
  StringRef last;
  for (uint64_t i = 0; i < sy.count(); i++) {
    auto e = readEntry<nos_archive_symbol>(slice, sy.offset + i * sy.entryBytes,
                                           sy.entryBytes);
    std::optional<StringRef> symName = tableString(strings, e.name);
    if (!symName || e.member >= members.size() ||
        members[e.member].kind != NOS_MEMBER_OBJECT)
      return fail("インデックスの " + Twine(i) +
                  " 番目の名前かメンバーが壊れている");
    if (i && last.compare(*symName) >= 0)
      return fail("インデックスが名前の昇順でない（" + *symName + "）");
    last = *symName;
    ctx.symtab->defineLazy(ctx.symtab->insert(*symName), nullptr, this,
                           e.member);
  }
  return true;
}

ObjectFile *ArchiveFile::extract(uint32_t member) {
  if (extracted[member])
    return nullptr;
  extracted[member] = true;
  const nos_member &m = members[member];
  StringRef memberName = *tableString(strings, m.name);
  auto *f = make<ObjectFile>(slice.slice(m.offset, m.bytes),
                             saver().save(name + "(" + memberName + ")"));
  return f->open() ? f : nullptr;
}

//===----------------------------------------------------------------------===//
// リンクの入力のイメージ
//===----------------------------------------------------------------------===//

bool ImageFile::fail(const Twine &why) const {
  error(name + ": " + why);
  return false;
}

// 読むのは STRINGS、REQUIRES、PROVIDES、EXPORTS、FORWARDS。ほかの知っている
// テーブルは中身を読まない。DETACHED のテーブル（関数名と DWARF）は CRITICAL
// でないので、知らないテーブルとして読み飛ばす。
static TableRule imageTableRule(uint32_t type) {
  switch (type) {
  case NOS_IMAGE_STRINGS:
    return {true, 0, false, false};
  case NOS_IMAGE_REQUIRES:
    return {true, NOS_MIN_PROVIDER, true, false};
  case NOS_IMAGE_PROVIDES:
    return {true, NOS_MIN_PROVIDER, false, false};
  case NOS_IMAGE_EXPORTS:
    return {true, NOS_MIN_EXPORT, false, false};
  case NOS_IMAGE_FORWARDS:
    return {true, NOS_MIN_FORWARD, true, false};
  case NOS_IMAGE_RELOCATIONS:
  case NOS_IMAGE_RELOCATION_DATA:
  case NOS_IMAGE_IMPORTS:
  case NOS_IMAGE_DRIVER:
  case NOS_IMAGE_RULES:
  case NOS_IMAGE_KERNEL:
  case NOS_IMAGE_BLOBS:
  case NOS_IMAGE_BLOB_DATA:
  case NOS_IMAGE_REPLACEMENTS:
  case NOS_IMAGE_TLS_ARGUMENTS: {
    TableRule r;
    r.skip = true;
    return r;
  }
  }
  return {};
}

bool ImageFile::open() {
  auto failFn = [&](const Twine &why) { return fail(why); };
  auto opened = SliceOpener{file, 0, failFn}.open();
  if (!opened)
    return false;
  kind = opened->kind;
  ArrayRef<uint8_t> slice = opened->slice;
  uint64_t head = opened->head;
  uint32_t headBytes = readEntry<uint32_t>(slice, head, 4);
  if (headBytes < NOS_MIN_IMAGE || !within(head, headBytes, slice.size()))
    return fail("イメージのヘッダーの大きさが合わない");
  auto h = readEntry<nos_image>(slice, head, headBytes);
  TableRef tables[NOS_IMAGE_FORWARDS + 1];
  if (!TableList{slice, h.table_count, h.table_bytes, h.tables, imageTableRule,
                 failFn}
           .read(tables))
    return false;
  StringRef names = tableBytes(slice, tables[NOS_IMAGE_STRINGS]);
  auto readProviders = [&](const TableRef &t, std::vector<Provider> &out,
                           const char *what) {
    for (uint64_t i = 0; i < t.count(); i++) {
      auto p = readEntry<nos_provider>(slice, t.offset + i * t.entryBytes,
                                       t.entryBytes);
      std::optional<StringRef> n = tableString(names, p.name);
      if (!n || n->empty())
        return fail(Twine(what) + " の " + Twine(i) +
                    " 番目の名前が STRINGS の外か空");
      out.push_back({*n, p.major, p.minor, p.flags});
    }
    return true;
  };
  if (!readProviders(tables[NOS_IMAGE_REQUIRES], required, "REQUIRES") ||
      !readProviders(tables[NOS_IMAGE_PROVIDES], provides, "PROVIDES"))
    return false;
  if (provides.empty())
    return fail("プロバイダーを提供しない（PROVIDES が無い）ので、リンクの入力"
                "にならない");
  const TableRef &ex = tables[NOS_IMAGE_EXPORTS];
  for (uint64_t i = 0; i < ex.count(); i++) {
    auto e = readEntry<nos_export>(slice, ex.offset + i * ex.entryBytes,
                                   ex.entryBytes);
    std::optional<StringRef> n = tableString(names, e.name);
    if (!n || n->empty() || e.provider >= provides.size() ||
        e.since > provides[e.provider].minor)
      return fail("エクスポートの " + Twine(i) +
                  " 番目の名前、プロバイダー、since が壊れている");
    exports.push_back({e.provider, *n, e.since, e.flags, false, 0});
  }
  const TableRef &fw = tables[NOS_IMAGE_FORWARDS];
  for (uint64_t i = 0; i < fw.count(); i++) {
    auto f = readEntry<nos_forward>(slice, fw.offset + i * fw.entryBytes,
                                    fw.entryBytes);
    std::optional<StringRef> n = tableString(names, f.name);
    if (!n || n->empty() || f.provider >= provides.size() ||
        f.target >= required.size() || f.since > provides[f.provider].minor)
      return fail("転送の " + Twine(i) +
                  " 番目の名前、プロバイダー、行き先、since が壊れている");
    exports.push_back({f.provider, *n, f.since, 0, true, f.target});
  }
  return true;
}

int ImageFile::provideIndex(StringRef provider, uint32_t major) const {
  for (size_t i = 0; i < provides.size(); i++)
    if (provides[i].name == provider && provides[i].major == major)
      return i;
  return -1;
}

//===----------------------------------------------------------------------===//
// セクション
//===----------------------------------------------------------------------===//

bool Section::isMapped() const {
  switch (role) {
  case NOS_ROLE_CODE:
  case NOS_ROLE_CONSTANT:
  case NOS_ROLE_DATA:
  case NOS_ROLE_ZERO:
  case NOS_ROLE_INIT:
  case NOS_ROLE_FINI:
    return true;
  }
  return false;
}

std::string Section::where(uint64_t offset) const {
  return (file->name + " のセクション " + name + "（+0x" +
          Twine::utohexstr(offset) + "）")
      .str();
}

bool isCIdentifier(StringRef name) {
  if (name.empty() || isDigit(name[0]))
    return false;
  return llvm::all_of(name, [](char c) { return isAlnum(c) || c == '_'; });
}

} // namespace lld::nos
