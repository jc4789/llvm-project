//===- Debug.cpp ----------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NDBG を書く（docs/nos.md の 10 章）。アーキテクチャーごとに、残った関数の記録だけを、イメージの中の位置で並べ直す。
//
//===----------------------------------------------------------------------===//

#include "Debug.h"
#include "Output.h"
#include "Symbols.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/STLExtras.h"
#include <map>

using namespace llvm;
using namespace llvm::object;

namespace lld::nos {

namespace {

struct ArchDebug {
  std::vector<nos_debug_function> functions;
  std::vector<nos_debug_line> lines;
  std::vector<nos_debug_inline> inlines;
};

class DebugWriter {
public:
  DebugWriter(function_ref<uint64_t(Chunk *, uint64_t)> positionOf)
      : positionOf(positionOf) {}

  ArchDebug collect(const Partition &p);
  StringsBuilder strings;
  NamesBuilder names{strings};

private:
  void addObject(ObjectInput &o, ArchDebug &out);
  function_ref<uint64_t(Chunk *, uint64_t)> positionOf;
};

void DebugWriter::addObject(ObjectInput &o, ArchDebug &out) {
  NOSSpan<nos_obj_debug_function> functions =
      o.file.table<nos_obj_debug_function>(NOS_TABLE_OBJECT_DEBUG_FUNCTIONS);
  if (functions.empty())
    return;
  NOSSpan<nos_obj_debug_line> lines =
      o.file.table<nos_obj_debug_line>(NOS_TABLE_OBJECT_DEBUG_LINES);
  NOSSpan<nos_debug_inline> inlines =
      o.file.table<nos_debug_inline>(NOS_TABLE_DEBUG_INLINES);
  auto path = [&](uint64_t index) {
    return names.addOne(o.file.names(index, 1).front());
  };

  // 残った関数のイメージの中の位置。捨てた関数と、捨てた REPEATABLE の定義の写し（残した定義のオブジェクトが同じ記録を
  // 持つ）は NOS_NO_INDEX
  std::vector<uint64_t> start(functions.size(), NOS_NO_INDEX);
  for (uint64_t k = 0; k < functions.size(); ++k) {
    const nos_obj_debug_function &f = functions[k];
    const nos_symbol &y = o.symbols[f.symbol];
    if (!(y.flags & NOS_SYM_DEFINED))
      continue;
    Chunk &c = o.chunks[y.chunk];
    if (c.kept || !c.live)
      continue;
    if (f.length == 0 || y.offset > c.bytes() || f.length > c.bytes() - y.offset) {
      error(o.path + "：デバッグ情報の関数 " + Twine(k) + " の範囲が、定義の塊の外に出る");
      continue;
    }
    start[k] = positionOf(&c, y.offset);
    out.functions.push_back({start[k], f.length, 0, 0});
    Span name = strings.add(o.file.text(f.name, f.name_bytes));
    out.functions.back().name = name.offset;
    out.functions.back().name_bytes = name.bytes;
  }

  // 残った行が指す展開と、その外側の展開だけを、元の順のまま移す（外側の展開は前の項のまま）
  std::vector<bool> used(inlines.size(), false);
  for (const nos_obj_debug_line &l : lines)
    if (start[l.function] != NOS_NO_INDEX)
      for (uint64_t i = l.inlined; i != NOS_NO_INDEX && !used[i]; i = inlines[i].parent)
        used[i] = true;
  std::vector<uint64_t> moved(inlines.size(), NOS_NO_INDEX);
  for (uint64_t i = 0; i < inlines.size(); ++i) {
    if (!used[i])
      continue;
    nos_debug_inline x = inlines[i];
    Span name = strings.add(o.file.text(x.name, x.name_bytes));
    x.name = name.offset;
    x.name_bytes = name.bytes;
    x.file = path(x.file);
    x.parent = x.parent == NOS_NO_INDEX ? NOS_NO_INDEX : moved[x.parent];
    moved[i] = out.inlines.size();
    out.inlines.push_back(x);
  }

  for (const nos_obj_debug_line &l : lines) {
    if (start[l.function] == NOS_NO_INDEX)
      continue;
    nos_debug_line x = {};
    x.start = start[l.function] + l.offset;
    x.file = path(l.file);
    x.line = l.line;
    x.column = l.column;
    x.inlined = l.inlined == NOS_NO_INDEX ? NOS_NO_INDEX : moved[l.inlined];
    out.lines.push_back(x);
  }
}

ArchDebug DebugWriter::collect(const Partition &p) {
  ArchDebug out;
  for (ObjectInput *o : p.objects)
    addObject(*o, out);
  llvm::sort(out.functions, [](const nos_debug_function &a, const nos_debug_function &b) {
    return a.start < b.start;
  });
  for (uint64_t i = 1; i < out.functions.size(); ++i)
    if (out.functions[i].start < out.functions[i - 1].start + out.functions[i - 1].length)
      error("アーキテクチャー " + p.architecture + " のデバッグ情報の関数の範囲が重なる");
  // 同じ位置の行は、後の行が、その位置の命令の行である
  llvm::stable_sort(out.lines, [](const nos_debug_line &a, const nos_debug_line &b) {
    return a.start < b.start;
  });
  std::vector<nos_debug_line> lines;
  for (const nos_debug_line &l : out.lines) {
    if (!lines.empty() && lines.back().start == l.start)
      lines.back() = l;
    else
      lines.push_back(l);
  }
  out.lines = std::move(lines);
  return out;
}

} // namespace

void writeDebugFile(StringRef path, ArrayRef<uint8_t> debugId,
                    function_ref<uint64_t(Chunk *, uint64_t)> positionOf) {
  DebugWriter w(positionOf);
  Span name = w.strings.add(ctx.arg.name);
  std::vector<ArchDebug> archs;
  std::vector<Span> archNames;
  for (const std::unique_ptr<Partition> &p : ctx.partitions) {
    archNames.push_back(w.strings.add(p->architecture));
    archs.push_back(w.collect(*p));
  }
  if (errorCount())
    return;

  std::vector<std::unique_ptr<OutTable>> owned;
  auto table = [&](uint64_t kind, uint64_t arch, uint64_t entryBytes) -> OutTable & {
    owned.push_back(std::make_unique<OutTable>(kind, arch, entryBytes));
    return *owned.back();
  };
  OutTable &archTable = table(NOS_TABLE_ARCHITECTURES, NOS_NO_INDEX, sizeof(nos_architecture));
  for (const Span &s : archNames) {
    nos_architecture a = {};
    a.name = s.offset;
    a.name_bytes = s.bytes;
    archTable.add(a);
  }
  OutTable &id = table(NOS_TABLE_DEBUG_ID, NOS_NO_INDEX, sizeof(nos_debug_id));
  id.addBytes(debugId);
  for (uint64_t a = 0; a < archs.size(); ++a) {
    OutTable &lines = table(NOS_TABLE_DEBUG_LINES, a, sizeof(nos_debug_line));
    for (const nos_debug_line &l : archs[a].lines)
      lines.add(l);
    OutTable &functions = table(NOS_TABLE_DEBUG_FUNCTIONS, a, sizeof(nos_debug_function));
    for (const nos_debug_function &f : archs[a].functions)
      functions.add(f);
    OutTable &inlines = table(NOS_TABLE_DEBUG_INLINES, a, sizeof(nos_debug_inline));
    for (const nos_debug_inline &i : archs[a].inlines)
      inlines.add(i);
  }
  OutTable &names = table(NOS_TABLE_NAMES, NOS_NO_INDEX, sizeof(nos_name));
  for (const nos_name &n : w.names.entries())
    names.add(n);
  table(NOS_TABLE_STRINGS, NOS_NO_INDEX, 0).addBytes(StringRef(w.strings.data()));

  std::vector<OutTable *> list;
  for (const std::unique_ptr<OutTable> &t : owned)
    list.push_back(t.get());
  uint64_t bytes = object::placeNOSFlatTables(list);
  std::vector<uint8_t> out = object::writeNOSFlatFile(NOS_KIND_DEBUG, name, list, bytes);
  if (verifyOutput(out, ".NDBG"))
    writeFile(path, out);
}

} // namespace lld::nos
