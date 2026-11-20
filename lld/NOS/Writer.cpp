//===- Writer.cpp ---------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS のイメージのファイル（nos.h）。スライスは一つで、コンテナのテーブルは
// 書かない（プログラムの宣言とアイコンは nos declare が入れる）。置き方：
//
//   ファイルの 0     struct nos_file、struct nos_slice
//   ファイルの 4096  スライス：struct nos_image、機能の配列、リージョンの記述、
//                    ページごとのリージョンの中身、テーブルの一覧、テーブルの
//                    中身（DETACHED のものを後ろにまとめる）
//
// スライスはコンテナのヘッダーと重ならず、ページ境界に揃う（nos.h の置き方）。
//
//===----------------------------------------------------------------------===//

#include "Writer.h"
#include "Declarations.h"
#include "InputFiles.h"
#include "Relocations.h"
#include "Symbols.h"
#include "Synthetic.h"
#include "Unwind.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/FileOutputBuffer.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Support/Parallel.h"
#include "llvm/Support/SHA256.h"
#include <cstring>
#include <map>
#include <set>

using namespace llvm;

namespace lld::nos {

static constexpr uint64_t pageBytes = 4096;
static constexpr uint64_t sliceOffset = pageBytes;

uint32_t StringTable::add(StringRef s) {
  auto [it, inserted] = offsets.try_emplace(CachedHashStringRef(s), 0);
  if (inserted) {
    if (bytes.size() + s.size() + 1 > UINT32_MAX)
      fatal("名前の表が 4 GiB を超える");
    it->second = bytes.size();
    bytes.append(s.data(), s.size());
    bytes.push_back('\0');
  }
  return it->second;
}

std::optional<uint64_t> entryAddress(const Ctx &ctx) {
  const Symbol *s = ctx.symtab->find(ctx.arg.entry);
  if (!s || s->kind != Symbol::Kind::Defined || !s->section->live ||
      s->section->role != NOS_ROLE_CODE) {
    error("エントリーポイント " + ctx.arg.entry +
          " が CODE のセクションに定義されていない");
    return std::nullopt;
  }
  return imageAddress(*s);
}

std::vector<uint64_t> writeRegions(const Ctx &ctx, const ImageLayout &layout,
                                   ArrayRef<uint8_t *> base) {
  struct Job {
    const Chunk *chunk;
    uint8_t *buf;
  };
  std::vector<Job> jobs;
  for (size_t i = 0; i < layout.regions.size(); i++) {
    const OutputRegion &r = layout.regions[i];
    for (const Chunk *c : r.chunks)
      if (c->address - r.address < r.fileBytes) // 0 で埋める部分は書かない
        jobs.push_back({c, base[i] + (c->address - r.address)});
  }
  std::vector<std::vector<uint64_t>> found(jobs.size());
  parallelFor(0, jobs.size(), [&](size_t i) {
    ChunkWriter w{ctx, {}};
    jobs[i].chunk->write(w, jobs[i].buf);
    found[i] = std::move(w.baseRelocations);
  });
  std::vector<uint64_t> out;
  for (std::vector<uint64_t> &v : found)
    llvm::append_range(out, v);
  llvm::sort(out);
  return out;
}

void writeFile(StringRef path, ArrayRef<uint8_t> bytes, bool executable) {
  Expected<std::unique_ptr<FileOutputBuffer>> buf = FileOutputBuffer::create(
      path, bytes.size(), executable ? FileOutputBuffer::F_executable : 0);
  if (!buf) {
    error("出力 " + path + " を作れない：" + toString(buf.takeError()));
    return;
  }
  std::memcpy((*buf)->getBufferStart(), bytes.data(), bytes.size());
  if (Error e = (*buf)->commit())
    error("出力 " + path + " を書けない：" + toString(std::move(e)));
}

namespace {
struct OutputTable {
  uint32_t flags = 0;
  uint32_t entryBytes = 0;
  std::vector<uint8_t> data;
  uint64_t offset = 0; // スライスの中
};

template <class T> void append(std::vector<uint8_t> &v, const T &x) {
  const uint8_t *p = reinterpret_cast<const uint8_t *>(&x);
  v.insert(v.end(), p, p + sizeof x);
}

class ImageWriter {
public:
  ImageWriter(Ctx &ctx, const Declarations &decl, const ImageLayout &layout,
              uint64_t entry)
      : ctx(ctx), decl(decl), layout(layout), entry(entry) {}
  void run();

private:
  void collectFeatures();
  void writeRegionData();
  void relocationTables();
  void providerTables();
  void importTable();
  void exportTable();
  void declarationTables();
  void kernelTable();
  void nameTables();
  void blobTables();
  void dwarfTables();
  void place();
  void writeHeader();
  void hash();

  template <class T>
  void table(uint32_t type, uint32_t flags, const std::vector<T> &entries) {
    if (entries.empty())
      return;
    OutputTable &t = tables[type];
    t.flags = flags;
    t.entryBytes = sizeof(T);
    for (const T &e : entries)
      append(t.data, e);
  }
  uint8_t *slice() { return file.data() + sliceOffset; }

  Ctx &ctx;
  const Declarations &decl;
  const ImageLayout &layout;
  const uint64_t entry;
  std::vector<uint8_t> file;
  std::vector<uint16_t> features;
  uint64_t featuresAt = 0, regionsAt = 0, tablesAt = 0, sliceBytes = 0;
  std::vector<uint64_t> regionFile; // リージョンの中身のスライスの中の位置
  std::vector<uint64_t> baseRelocations;
  StringTable strings;
  std::map<uint32_t, OutputTable> tables; // 種類の昇順が一覧の順
};
} // namespace

// 残ったセクションを持つオブジェクトの機能の和。
void ImageWriter::collectFeatures() {
  std::set<uint16_t> all;
  for (const ObjectFile *f : ctx.objects)
    if (llvm::any_of(f->sections, [](const Section *s) { return s->live; }))
      all.insert(f->features.begin(), f->features.end());
  features.assign(all.begin(), all.end());
}

// リージョンのファイルの中のデータは、ページを分け合わず、最後のページの
// 終わりまでスライスの中にあり、file_bytes の後ろは 0 でほかのものを置かない
// （nos.h の struct nos_region の下の注釈）。テーブルはその後ろに置く。
void ImageWriter::writeRegionData() {
  featuresAt = sizeof(nos_image);
  regionsAt = alignTo(featuresAt + 2 * features.size(), 8);
  uint64_t at = alignTo(regionsAt + sizeof(nos_region) * layout.regions.size(),
                        pageBytes);
  for (const OutputRegion &r : layout.regions) {
    regionFile.push_back(r.fileBytes ? at : 0);
    at = alignTo(at + r.fileBytes, pageBytes);
  }
  sliceBytes = at;
  file.assign(sliceOffset + sliceBytes, 0);
  std::vector<uint8_t *> base;
  for (size_t i = 0; i < layout.regions.size(); i++) {
    base.push_back(slice() + regionFile[i]);
    // CODE の詰め物は int3
    if (layout.regions[i].kind == NOS_REGION_CODE)
      std::memset(base.back(), 0xcc, layout.regions[i].fileBytes);
  }
  baseRelocations = writeRegions(ctx, layout, base);
}

// リージョンごとの run：uint32_t start[pages + 1] と uint16_t offset[]。
void ImageWriter::relocationTables() {
  if (baseRelocations.empty())
    return;
  std::vector<nos_relocation_run> runs;
  std::vector<uint8_t> data;
  size_t next = 0;
  for (uint32_t i = 0; i < layout.regions.size(); i++) {
    const OutputRegion &r = layout.regions[i];
    size_t first = next;
    while (next < baseRelocations.size() &&
           baseRelocations[next] < r.address + r.fileBytes) {
      assert(baseRelocations[next] >= r.address &&
             baseRelocations[next] + 8 <= r.address + r.fileBytes &&
             (r.kind == NOS_REGION_RELOCATED || r.kind == NOS_REGION_DATA) &&
             "走査がリロケーションを持てるリージョンに置いた");
      next++;
    }
    if (first == next)
      continue;
    uint64_t pages = divideCeil(r.fileBytes, pageBytes);
    std::vector<uint32_t> start(pages + 1, 0);
    for (size_t k = first; k < next; k++)
      start[(baseRelocations[k] - r.address) / pageBytes + 1]++;
    for (uint64_t p = 1; p <= pages; p++)
      start[p] += start[p - 1];
    data.resize(alignTo(data.size(), 4));
    nos_relocation_run run = {i, NOS_RELOCATE_ADD64, data.size(), 0};
    for (uint32_t s : start)
      append(data, s);
    run.entries = data.size();
    for (size_t k = first; k < next; k++)
      append(data, uint16_t((baseRelocations[k] - r.address) % pageBytes));
    runs.push_back(run);
  }
  assert(next == baseRelocations.size() &&
         "ベースリロケーションがリージョンの外");
  table(NOS_IMAGE_RELOCATIONS, NOS_TABLE_CRITICAL, runs);
  OutputTable &t = tables[NOS_IMAGE_RELOCATION_DATA];
  t.flags = NOS_TABLE_CRITICAL;
  t.data = std::move(data);
}

void ImageWriter::providerTables() {
  auto providers = [&](const std::vector<Provider> &list) {
    std::vector<nos_provider> out;
    for (const Provider &p : list)
      out.push_back({strings.add(p.name), p.major, p.minor, 0});
    return out;
  };
  table(NOS_IMAGE_REQUIRES, NOS_TABLE_CRITICAL, providers(decl.required));
  table(NOS_IMAGE_PROVIDES, 0, providers(decl.provided));
}

// ドライバーのインポート：スロットと、CONSTANT（RELOCATED に置いた）か DATA
// のセクションの中の 8 byte。
void ImageWriter::importTable() {
  if (ctx.arg.kind != OutputKind::Driver)
    return;
  std::vector<nos_import> out;
  for (const Symbol *s : ctx.slots->symbols)
    if (classify(ctx, *s) == Target::Import)
      out.push_back({ctx.slots->slotAddress(*s), 0, s->importProvider,
                     strings.add(s->name)});
  for (const DataImport &d : ctx.dataImports) {
    uint64_t slot = d.section->address + d.offset;
    if (slot % 8) {
      error(d.section->where(d.offset) + "：インポート " + d.sym->name +
            " の場所が 8 byte に揃わない");
      continue;
    }
    out.push_back(
        {slot, d.addend, d.sym->importProvider, strings.add(d.sym->name)});
  }
  llvm::sort(out, [](const nos_import &a, const nos_import &b) {
    return a.slot < b.slot;
  });
  table(NOS_IMAGE_IMPORTS, NOS_TABLE_CRITICAL, out);
}

// (プロバイダーの番号, 名前の byte) の昇順。
void ImageWriter::exportTable() {
  struct Item {
    uint32_t provider;
    StringRef name;
    uint64_t address;
  };
  std::vector<Item> items;
  for (const ListedName &e : ctx.arg.exports) {
    int provider = decl.provideIndex(e.provider);
    const Symbol *s = ctx.symtab->find(e.name);
    if (provider < 0)
      error("エクスポート " + e.name + " のプロバイダー " + e.provider +
            " を、イメージが提供していない（nos.provides）");
    else if (s && classify(ctx, *s) == Target::Tls)
      // TLS の解決の関数は自分のイメージの TLS ブロックだけを扱う
      // （docs/nos.md の 5.5）。
      error("TLS のシンボル " + e.name + " はエクスポートにならない");
    else if (!s || classify(ctx, *s) != Target::Image)
      error("エクスポートするシンボル " + e.name +
            " がイメージの中に定義されていない");
    else if (s->visibility != NOS_VISIBILITY_EXPORTABLE)
      error("シンボル " + e.name +
            " は visibility が IMAGE なので、エクスポートにできない");
    else
      items.push_back({uint32_t(provider), e.name, imageAddress(*s)});
  }
  llvm::sort(items, [](const Item &a, const Item &b) {
    return std::tie(a.provider, a.name) < std::tie(b.provider, b.name);
  });
  std::vector<nos_export> out;
  for (size_t i = 0; i < items.size(); i++) {
    if (i && items[i].provider == items[i - 1].provider &&
        items[i].name == items[i - 1].name) {
      error("エクスポート " + items[i].name + " が一覧に二つある");
      continue;
    }
    out.push_back(
        {items[i].address, items[i].provider, strings.add(items[i].name)});
  }
  table(NOS_IMAGE_EXPORTS, 0, out);
}

void ImageWriter::declarationTables() {
  if (decl.driver)
    table(NOS_IMAGE_DRIVER, 0,
          std::vector<nos_driver>{
              {decl.driver->flags, strings.add(decl.driver->name)}});
  if (!decl.rules.empty()) {
    OutputTable &t = tables[NOS_IMAGE_RULES];
    t.entryBytes = NOS_RULE_TERM_BYTES;
    t.data = decl.rules;
  }
}

// 段数ごとのエントリー（カーネルの宣言 nos.kernel から、段数の昇順）。
// ブートローダーは image の範囲から align に揃えてベースを選ぶので、揃えた
// 下限からイメージ全体が収まること。
void ImageWriter::kernelTable() {
  if (ctx.arg.kind != OutputKind::Kernel)
    return;
  std::vector<nos_kernel> out;
  for (const KernelDeclaration &k : decl.kernels) {
    uint64_t base = alignTo(k.entry.image_low, layout.align);
    if (base < k.entry.image_low || base > k.entry.image_high ||
        k.entry.image_high - base < layout.span)
      error(k.section->where(k.offset) + "：" + Twine(k.entry.levels) +
            " 段のイメージの範囲に、イメージ（0x" +
            Twine::utohexstr(layout.span) + " byte、0x" +
            Twine::utohexstr(layout.align) + " に揃う）が収まらない");
    out.push_back(k.entry);
  }
  table(NOS_IMAGE_KERNEL, NOS_TABLE_CRITICAL, out);
}

// 関数名：大きさを持つ FUNCTION のシンボル。同じ先頭の関数は一つ（グローバルを
// 先に）。
void ImageWriter::nameTables() {
  if (ctx.arg.strip)
    return;
  struct Item {
    uint64_t start, bytes;
    StringRef name;
    bool local;
  };
  std::vector<Item> items;
  auto consider = [&](const Symbol *s) {
    if (s->kind == Symbol::Kind::Defined && s->type == NOS_SYMBOL_FUNCTION &&
        s->size && !s->name.empty() && s->section->live &&
        s->section->role == NOS_ROLE_CODE)
      items.push_back({imageAddress(*s), s->size, s->name, s->local});
  };
  for (const ObjectFile *f : ctx.objects)
    for (const Symbol *s : f->symbols)
      if (s->local)
        consider(s);
  for (const Symbol *s : ctx.symtab->symbols())
    consider(s);
  llvm::stable_sort(items, [](const Item &a, const Item &b) {
    return std::tie(a.start, a.local) < std::tie(b.start, b.local);
  });
  StringTable names;
  std::vector<nos_name> out;
  for (size_t i = 0; i < items.size(); i++)
    if (!i || items[i].start != items[i - 1].start)
      out.push_back(
          {items[i].start, items[i].bytes, names.add(items[i].name), 0});
  if (out.empty())
    return;
  table(NOS_IMAGE_NAMES, NOS_TABLE_DETACHED, out);
  OutputTable &t = tables[NOS_IMAGE_NAME_STRINGS];
  t.flags = NOS_TABLE_DETACHED;
  t.data.assign(names.data().begin(), names.data().end());
}

void ImageWriter::blobTables() {
  if (layout.blobs.empty())
    return;
  std::vector<uint8_t> data(layout.blobBytes, 0);
  std::vector<nos_blob> out;
  ChunkWriter w{ctx, {}};
  for (const Section *sec : layout.blobs) {
    sec->write(w, data.data() + sec->address);
    out.push_back({strings.add(sec->name), 0, sec->address, sec->size});
  }
  table(NOS_IMAGE_BLOBS, 0, out);
  tables[NOS_IMAGE_BLOB_DATA].data = std::move(data);
}

// DWARF の部分ごとのテーブル。セクションは並列に書く（DWARF の中の値は
// ベースリロケーションを持たない）。
void ImageWriter::dwarfTables() {
  std::vector<std::pair<const Section *, uint8_t *>> jobs;
  for (uint32_t part = NOS_DWARF_INFO; part <= NOS_DWARF_PUBTYPES; part++) {
    if (layout.dwarf[part].empty())
      continue;
    OutputTable &t = tables[NOS_IMAGE_DWARF + part];
    t.flags = NOS_TABLE_DETACHED;
    t.data.assign(layout.dwarfBytes[part], 0);
    for (const Section *sec : layout.dwarf[part])
      jobs.push_back({sec, t.data.data() + sec->address});
  }
  parallelFor(0, jobs.size(), [&](size_t i) {
    ChunkWriter w{ctx, {}};
    jobs[i].first->write(w, jobs[i].second);
  });
}

// テーブルの一覧はリージョンの中身の後。中身は DETACHED でないものを先に。
void ImageWriter::place() {
  tablesAt = alignTo(sliceBytes, 8);
  uint64_t at = tablesAt + sizeof(nos_table) * tables.size();
  for (bool detached : {false, true}) {
    for (auto &[type, t] : tables) {
      if (bool(t.flags & NOS_TABLE_DETACHED) != detached)
        continue;
      at = alignTo(at, 8);
      t.offset = at;
      at += t.data.size();
    }
  }
  sliceBytes = at;
  file.resize(sliceOffset + sliceBytes, 0);
  uint64_t list = tablesAt;
  for (auto &[type, t] : tables) {
    nos_table d = {type, t.flags, t.entryBytes, 0, t.offset, t.data.size()};
    std::memcpy(slice() + list, &d, sizeof d);
    list += sizeof d;
    if (!t.data.empty())
      std::memcpy(slice() + t.offset, t.data.data(), t.data.size());
  }
}

static uint32_t imageKind(OutputKind kind) {
  switch (kind) {
  case OutputKind::Program:
    return NOS_KIND_PROGRAM;
  case OutputKind::Library:
    return NOS_KIND_LIBRARY;
  case OutputKind::Driver:
    return NOS_KIND_DRIVER;
  case OutputKind::Kernel:
    return NOS_KIND_KERNEL;
  case OutputKind::Object:
  case OutputKind::Uefi:
    break;
  }
  llvm_unreachable(".NOS のイメージの種類だけ");
}

void ImageWriter::writeHeader() {
  nos_file f = {{NOS_MAGIC_BYTES},
                NOS_FORMAT,
                imageKind(ctx.arg.kind),
                sizeof(nos_file),
                1,
                sizeof(nos_slice),
                0,
                sizeof(nos_table),
                0,
                sizeof(nos_file),
                0};
  nos_slice s = {NOS_MACHINE_X86_64, 0, sliceOffset, sliceBytes, 0};
  std::memcpy(file.data(), &f, sizeof f);
  std::memcpy(file.data() + sizeof f, &s, sizeof s);

  nos_image h = {};
  h.head_bytes = sizeof h;
  h.page_shift = 12;
  h.region_count = layout.regions.size();
  h.region_bytes = sizeof(nos_region);
  h.table_count = tables.size();
  h.table_bytes = sizeof(nos_table);
  h.feature_count = features.size();
  h.hash_kind = NOS_HASH_SHA256;
  h.features = featuresAt;
  h.regions = regionsAt;
  h.tables = tablesAt;
  h.align = layout.align;
  h.span = layout.span;
  h.entry = entry;
  if (ctx.runsInProcess()) {
    h.init = layout.init;
    h.fini = layout.fini;
    h.tls = layout.tls;
    h.tls_bytes = layout.tlsBytes;
    h.tls_align = layout.tlsAlign;
    if (ctx.unwind) {
      h.unwind = {ctx.unwind->address, ctx.unwind->size};
      h.unwind_index = {ctx.unwindIndex->address, ctx.unwindIndex->size};
    }
  }
  std::memcpy(slice(), &h, sizeof h);
  std::memcpy(slice() + featuresAt, features.data(), 2 * features.size());
  for (size_t i = 0; i < layout.regions.size(); i++) {
    const OutputRegion &r = layout.regions[i];
    nos_region d = {r.kind,        0,          r.address, r.memoryBytes,
                    regionFile[i], r.fileBytes};
    std::memcpy(slice() + regionsAt + i * sizeof d, &d, sizeof d);
  }
}

// nos.h の「ハッシュ」の 1 から 4。
void ImageWriter::hash() {
  SHA256 sha;
  nos_image h;
  std::memcpy(&h, slice(), sizeof h);
  h.table_count = 0;
  std::memset(h.hash, 0, sizeof h.hash);
  h.features = h.regions = h.tables = 0;
  sha.update(ArrayRef(reinterpret_cast<const uint8_t *>(&h), sizeof h));
  sha.update(ArrayRef(slice() + featuresAt, 2 * features.size()));
  for (size_t i = 0; i < layout.regions.size(); i++) {
    nos_region d;
    std::memcpy(&d, slice() + regionsAt + i * sizeof d, sizeof d);
    d.file_offset = 0;
    sha.update(ArrayRef(reinterpret_cast<const uint8_t *>(&d), sizeof d));
    sha.update(ArrayRef(slice() + regionFile[i], d.file_bytes));
  }
  for (size_t i = 0; i < tables.size(); i++) {
    nos_table d;
    std::memcpy(&d, slice() + tablesAt + i * sizeof d, sizeof d);
    if (d.flags & NOS_TABLE_DETACHED)
      continue;
    uint64_t offset = d.offset;
    d.offset = 0;
    sha.update(ArrayRef(reinterpret_cast<const uint8_t *>(&d), sizeof d));
    sha.update(ArrayRef(slice() + offset, d.bytes));
  }
  std::array<uint8_t, 32> digest = sha.final();
  std::memcpy(slice() + offsetof(nos_image, hash), digest.data(),
              digest.size());
}

void ImageWriter::run() {
  collectFeatures();
  writeRegionData();
  relocationTables();
  providerTables();
  importTable();
  exportTable();
  declarationTables();
  kernelTable();
  nameTables();
  blobTables();
  dwarfTables();
  ArrayRef<uint8_t> names = strings.data();
  if (!names.empty())
    tables[NOS_IMAGE_STRINGS].data.assign(names.begin(), names.end());
  if (errorCount())
    return;
  place();
  writeHeader();
  hash();
  writeFile(ctx.arg.output, file, true);
}

void writeImage(Ctx &ctx, const Declarations &decl, const ImageLayout &layout,
                uint64_t entry) {
  ImageWriter(ctx, decl, layout, entry).run();
}

} // namespace lld::nos
