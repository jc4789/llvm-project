//===- Partial.cpp --------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 部分リンク（--kind=object、docs/nos.md の 5.5）。一つのアーキテクチャーのオブジェクトを、複数の翻訳単位を持つ一つの
// .NOBJ にまとめる。塊は捨てず（届く塊はイメージのリンクが決める）、REPEATABLE の定義だけを一つにする。解けた参照は定義の
// 名前に、解けない参照は一つの未定義の名前に、インポートは同じ相手の一つの名前にまとめる。
//
//===----------------------------------------------------------------------===//

#include "Partial.h"
#include "Output.h"
#include "Symbols.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/STLExtras.h"
#include <map>
#include <set>
#include <tuple>

using namespace llvm;
using namespace llvm::object;

namespace lld::nos {

namespace {


class ObjectWriter {
public:
  explicit ObjectWriter(Partition &p) : p(p) {}
  void run();

private:
  void checkReferences();
  static bool leavesOut(const Chunk &c);
  void addChunks();
  void addSymbols();
  void addRelocations();
  void addPaths();
  void addDebug();
  uint64_t symbolFor(ObjectInput &o, uint64_t i);
  uint64_t newSymbol(const NOSKey &key, uint64_t scope, uint64_t flags,
                     uint64_t chunk, uint64_t offset, uint64_t size,
                     uint64_t importIndex);
  uint64_t importFor(StringRef library, bool optional);

  Partition &p;
  StringsBuilder strings;
  ShapesBuilder shapes;
  NamesBuilder names{strings};

  std::vector<nos_chunk> chunks;
  std::vector<Chunk *> chunkSource;
  DenseMap<const Chunk *, uint64_t> chunkIndex;
  std::map<uint64_t, uint64_t> unitIndex;
  std::vector<uint8_t> content;

  std::vector<nos_symbol> symbols;
  std::map<std::pair<const ObjectInput *, uint64_t>, uint64_t> localIndex;
  DenseMap<const Definition *, uint64_t> definitionIndex;
  std::map<std::tuple<std::string, std::string, uint64_t>, uint64_t> undefinedIndex;
  std::map<std::pair<const Import *, uint64_t>, uint64_t> importSymbolIndex;

  std::vector<nos_obj_import> imports;
  std::map<std::pair<std::string, bool>, uint64_t> importIndex;
  std::vector<nos_relocation> relocations;
  std::vector<nos_obj_path> paths;
  std::vector<nos_obj_debug_function> debugFunctions;
  std::vector<nos_obj_debug_line> debugLines;
  std::vector<nos_debug_inline> debugInlines;
};

/// 解けない参照のうち、同じ名前の定義があるのに結ばない物（形、関数かデータか、スレッドごとのデータかの食い違い）は、
/// どのリンクでも結ばないので、ここで誤りにする。定義の無い名前は、後のリンクで解く。
void ObjectWriter::checkReferences() {
  std::set<std::string> reported;
  for (ObjectInput *o : p.objects)
    for (uint64_t i = 0; i < o->symbols.size(); ++i) {
      const Target &t = o->targets[i];
      if (t.kind != Target::Kind::Unresolved)
        continue;
      auto it = p.definitions.find(o->name(i));
      if (it != p.definitions.end() && !it->second.empty() &&
          reported.insert(t.problem).second)
        error(t.problem);
    }
}

/// 塊 c を出力に入れないか：捨てた REPEATABLE の定義と、その関数の巻き戻しの記録（残した定義のオブジェクトの記録が表す）。
bool ObjectWriter::leavesOut(const Chunk &c) {
  if (c.kept)
    return true;
  if (c.kind() != NOS_CHUNK_UNWIND || c.relocations.empty())
    return false;
  return all_of(c.relocations, [&](const nos_relocation &r) {
    if (r.offset % c.raw->entry_bytes != offsetof(nos_obj_unwind, start))
      return true;
    if (r.symbol == NOS_NO_INDEX)
      return false;
    const nos_symbol &function = c.file->symbols[r.symbol];
    return (function.flags & NOS_SYM_DEFINED) &&
           c.file->chunks[function.chunk].kept;
  });
}

void ObjectWriter::addChunks() {
  for (ObjectInput *o : p.objects)
    for (Chunk &c : o->chunks) {
      if (leavesOut(c))
        continue;
      nos_chunk x = *c.raw;
      x.unit = unitIndex.try_emplace(c.unit, unitIndex.size()).first->second;
      x.data_offset = 0;
      if (!c.data.empty()) {
        content.resize(alignUp(content.size(), 8));
        x.data_offset = content.size();
        content.insert(content.end(), c.data.begin(), c.data.end());
      }
      Span name = strings.add(o->file.text(c.raw->name, c.raw->name_bytes));
      x.name = name.offset;
      x.name_bytes = name.bytes;
      Span features = names.addRun(c.features);
      x.feature_first = features.offset;
      x.feature_count = features.bytes;
      x.reloc_first = 0;
      x.reloc_count = 0;
      chunkIndex[&c] = chunks.size();
      chunks.push_back(x);
      chunkSource.push_back(&c);
    }
}

uint64_t ObjectWriter::newSymbol(const NOSKey &key, uint64_t scope,
                                 uint64_t flags, uint64_t chunk,
                                 uint64_t offset, uint64_t size,
                                 uint64_t importIndex) {
  nos_symbol y = {};
  Span name = strings.add(key.Name);
  Span shape = shapes.add(key.Shape);
  y.name = name.offset;
  y.name_bytes = name.bytes;
  y.shape = shape.offset;
  y.shape_bytes = shape.bytes;
  y.scope = scope;
  y.flags = flags;
  y.chunk = chunk;
  y.offset = offset;
  y.size = size;
  y.import_index = importIndex;
  symbols.push_back(y);
  return symbols.size() - 1;
}

uint64_t ObjectWriter::importFor(StringRef library, bool optional) {
  auto [it, inserted] = importIndex.try_emplace({library.str(), optional}, imports.size());
  if (inserted) {
    nos_obj_import m = {};
    Span s = strings.add(library);
    m.library = s.offset;
    m.library_bytes = s.bytes;
    m.flags = optional ? NOS_IMPORT_OPTIONAL : 0;
    imports.push_back(m);
  }
  return it->second;
}

/// 入力の名前 i（オブジェクト o）の、出力の名前。同じ物を指す名前は、一つの出力の名前になる。
uint64_t ObjectWriter::symbolFor(ObjectInput &o, uint64_t i) {
  const nos_symbol &y = o.symbols[i];
  const Target &t = o.targets[i];
  if (t.isDefined() && t.definition) {
    const Definition *d = t.definition;
    auto it = definitionIndex.find(d);
    if (it != definitionIndex.end())
      return it->second;
    const nos_symbol &dy = d->file->symbols[d->symbol];
    uint64_t index = newSymbol(d->key, NOS_SCOPE_IMAGE, dy.flags,
                               chunkIndex.at(keptChunk(d->chunk)), d->offset,
                               dy.size, NOS_NO_INDEX);
    definitionIndex[d] = index;
    return index;
  }
  if (t.isDefined()) {
    auto [it, inserted] = localIndex.try_emplace({&o, i}, 0);
    if (inserted)
      it->second = newSymbol(o.key(i), NOS_SCOPE_LOCAL, y.flags,
                             chunkIndex.at(keptChunk(&o.chunks[y.chunk])), y.offset,
                             y.size, NOS_NO_INDEX);
    return it->second;
  }
  if (t.isImport()) {
    auto [it, inserted] = importSymbolIndex.try_emplace({t.import, y.flags}, 0);
    if (inserted)
      it->second = newSymbol(t.import->key, NOS_SCOPE_IMAGE, y.flags, NOS_NO_INDEX, 0,
                             0, importFor(t.import->library, t.import->optional));
    return it->second;
  }
  NOSKey key = o.key(i);
  uint64_t flags = y.flags & (NOS_SYM_FUNCTION | NOS_SYM_THREAD);
  auto [it, inserted] =
      undefinedIndex.try_emplace({key.Name.str(), key.Shape.str(), flags}, 0);
  if (inserted)
    it->second = newSymbol(key, NOS_SCOPE_IMAGE, flags, NOS_NO_INDEX, 0, 0, NOS_NO_INDEX);
  return it->second;
}

/// 名前の並び：定義（局所の名前を含む）、インポート、解けない参照を、入力の順に。出力に入れない塊の局所の名前は、
/// 書き換えの項が指す時にだけ足す。
void ObjectWriter::addSymbols() {
  for (ObjectInput *o : p.objects)
    for (uint64_t i = 0; i < o->symbols.size(); ++i) {
      const nos_symbol &y = o->symbols[i];
      if ((y.flags & NOS_SYM_DEFINED) && y.scope == NOS_SCOPE_LOCAL &&
          leavesOut(o->chunks[y.chunk]))
        continue;
      symbolFor(*o, i);
    }
}

void ObjectWriter::addRelocations() {
  for (uint64_t k = 0; k < chunks.size(); ++k) {
    Chunk &c = *chunkSource[k];
    if (c.relocations.empty())
      continue;
    chunks[k].reloc_first = relocations.size();
    chunks[k].reloc_count = c.relocations.size();
    for (const nos_relocation &r : c.relocations) {
      nos_relocation x = r;
      if (r.symbol != NOS_NO_INDEX)
        x.symbol = symbolFor(*c.file, r.symbol);
      relocations.push_back(x);
    }
  }
}

void ObjectWriter::addPaths() {
  for (ObjectInput *o : p.objects)
    for (const nos_obj_path &pp : o->paths) {
      const nos_symbol &base = o->symbols[pp.base];
      // 捨てた REPEATABLE の定義の道は、残した定義のオブジェクトが同じ並びを持つ
      if ((base.flags & NOS_SYM_DEFINED) && o->chunks[base.chunk].kept)
        continue;
      nos_obj_path x = {};
      x.base = symbolFor(*o, pp.base);
      x.entry = symbolFor(*o, pp.entry);
      Span features = names.addRun(o->features(pp.feature_first, pp.feature_count));
      x.feature_first = features.offset;
      x.feature_count = features.bytes;
      Span cpu = strings.add(o->file.text(pp.cpu, pp.cpu_bytes));
      x.cpu = cpu.offset;
      x.cpu_bytes = cpu.bytes;
      paths.push_back(x);
    }
}

void ObjectWriter::addDebug() {
  for (ObjectInput *o : p.objects) {
    NOSSpan<nos_obj_debug_function> functions =
        o->file.table<nos_obj_debug_function>(NOS_TABLE_OBJECT_DEBUG_FUNCTIONS);
    NOSSpan<nos_obj_debug_line> lines =
        o->file.table<nos_obj_debug_line>(NOS_TABLE_OBJECT_DEBUG_LINES);
    NOSSpan<nos_debug_inline> inlines =
        o->file.table<nos_debug_inline>(NOS_TABLE_DEBUG_INLINES);
    auto path = [&](uint64_t index) {
      return names.addOne(o->file.names(index, 1).front());
    };
    uint64_t inlineBase = debugInlines.size();
    for (nos_debug_inline x : inlines) {
      Span name = strings.add(o->file.text(x.name, x.name_bytes));
      x.name = name.offset;
      x.name_bytes = name.bytes;
      x.file = path(x.file);
      if (x.parent != NOS_NO_INDEX)
        x.parent += inlineBase;
      debugInlines.push_back(x);
    }
    // 捨てた REPEATABLE の定義の関数は、残した定義のオブジェクトの記録が表す
    std::vector<uint64_t> moved(functions.size(), NOS_NO_INDEX);
    for (uint64_t k = 0; k < functions.size(); ++k) {
      const nos_obj_debug_function &f = functions[k];
      const nos_symbol &y = o->symbols[f.symbol];
      if ((y.flags & NOS_SYM_DEFINED) && o->chunks[y.chunk].kept)
        continue;
      nos_obj_debug_function x = f;
      x.symbol = symbolFor(*o, f.symbol);
      Span name = strings.add(o->file.text(f.name, f.name_bytes));
      x.name = name.offset;
      x.name_bytes = name.bytes;
      moved[k] = debugFunctions.size();
      debugFunctions.push_back(x);
    }
    for (nos_obj_debug_line x : lines) {
      if (moved[x.function] == NOS_NO_INDEX)
        continue;
      x.function = moved[x.function];
      x.file = path(x.file);
      if (x.inlined != NOS_NO_INDEX)
        x.inlined += inlineBase;
      debugLines.push_back(x);
    }
  }
}

void ObjectWriter::run() {
  checkReferences();
  if (errorCount())
    return;
  addChunks();
  addSymbols();
  addRelocations();
  addPaths();
  addDebug();

  // オブジェクトの ARCHITECTURES の機能は、入力の機能の和
  std::set<StringRef> features;
  for (ObjectInput *o : p.objects) {
    const nos_architecture &a = o->file.architectures()[0];
    for (StringRef f : o->file.names(a.feature_first, a.feature_count))
      features.insert(f);
  }
  nos_architecture arch = {};
  Span archName = strings.add(p.architecture);
  arch.name = archName.offset;
  arch.name_bytes = archName.bytes;
  arch.flags = p.branchTargets ? NOS_ARCHITECTURE_BRANCH_TARGETS : 0;
  Span run = names.addRun(std::vector<StringRef>(features.begin(), features.end()));
  arch.feature_first = run.offset;
  arch.feature_count = run.bytes;

  std::vector<std::unique_ptr<OutTable>> owned;
  auto table = [&](uint64_t kind, uint64_t entryBytes) -> OutTable & {
    owned.push_back(std::make_unique<OutTable>(kind, NOS_NO_INDEX, entryBytes));
    return *owned.back();
  };
  auto fill = [&](uint64_t kind, const auto &entries) {
    using T = typename std::decay_t<decltype(entries)>::value_type;
    OutTable &t = table(kind, sizeof(T));
    for (const T &e : entries)
      t.add(e);
    return &t;
  };
  table(NOS_TABLE_ARCHITECTURES, sizeof(nos_architecture)).add(arch);
  OutTable *chunkTable = fill(NOS_TABLE_CHUNKS, chunks);
  fill(NOS_TABLE_SYMBOLS, symbols);
  fill(NOS_TABLE_RELOCATIONS, relocations);
  fill(NOS_TABLE_OBJECT_IMPORTS, imports);
  fill(NOS_TABLE_OBJECT_PATHS, paths);
  fill(NOS_TABLE_OBJECT_DEBUG_FUNCTIONS, debugFunctions);
  fill(NOS_TABLE_OBJECT_DEBUG_LINES, debugLines);
  fill(NOS_TABLE_DEBUG_INLINES, debugInlines);
  fill(NOS_TABLE_NAMES, names.entries());
  table(NOS_TABLE_SHAPES, 0).addBytes(StringRef(shapes.data()));
  table(NOS_TABLE_STRINGS, 0).addBytes(StringRef(strings.data()));

  std::vector<OutTable *> list;
  for (const std::unique_ptr<OutTable> &t : owned)
    list.push_back(t.get());
  // 塊の中身は表の後ろに置く。CHUNKS の大きさは位置に依らないので、置いた後に位置を書き直す
  uint64_t base = object::placeNOSFlatTables(list);
  chunkTable->content.clear();
  for (nos_chunk x : chunks) {
    if (!(nos_rule_chunk(x.kind)->flags & NOS_CHUNK_RULE_CONTENT) || x.bytes == 0)
      x.data_offset = 0;
    else
      x.data_offset += base;
    chunkTable->add(x);
  }
  std::vector<uint8_t> out =
      object::writeNOSFlatFile(NOS_KIND_OBJECT, Span{}, list, alignUp(base + content.size(), 8));
  if (!content.empty())
    std::memcpy(out.data() + base, content.data(), content.size());
  if (base + content.size() > NOS_POSITION_MAX)
    error("オブジェクトが大きすぎる（位置と大きさの和は 2^63 未満：docs/nos.md の 9 章）");
  else if (verifyOutput(out, "オブジェクト"))
    writeFile(ctx.arg.out, out);
}

} // namespace

void writeObject() { ObjectWriter(*ctx.partitions.front()).run(); }

} // namespace lld::nos
