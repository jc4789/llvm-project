//===- MarkLive.cpp -------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 届く塊を決める（docs/nos.md の 5.1、5.5）。入口、エクスポート、表の塊からたどり、届かない塊を捨てる。表の塊と旗 KEEP
// の塊は、その翻訳単位の塊が一つでも残る時に残る。リンカーが中間表現からコードにした翻訳単位は、コードにする前に残ると
// 決めたので、全部残る（5.7）。巻き戻しの記録は、記録する関数が残る時に残り、スコープの表を残す。
//
//===----------------------------------------------------------------------===//

#include "MarkLive.h"
#include "Symbols.h"
#include "lld/Common/ErrorHandler.h"
#include <cstddef>
#include <map>
#include <set>

using namespace llvm;

namespace lld::nos {

namespace {

class Marker {
public:
  explicit Marker(Partition &p) : p(p) {
    for (ObjectInput *o : p.objects)
      for (Chunk &c : o->chunks)
        if (c.isTable() || (c.raw->flags & NOS_CHUNK_KEEP) ||
            c.kind() == NOS_CHUNK_ATTACHED)
          withUnit[c.unit].push_back(&c);
  }

  void run() {
    for (ObjectInput *o : p.objects)
      if (o->compiled)
        for (uint64_t u = 0; u < o->unitCount; ++u)
          markUnit(o->unitBase + u);
    if (p.entry.kind != Target::Kind::None)
      mark(p.entry);
    for (const ExportEntry &e : p.exports) {
      Target t;
      t.kind = Target::Kind::Defined;
      t.chunk = e.definition->chunk;
      t.offset = e.definition->offset;
      mark(t);
    }
    do {
      drain();
      markUnwindScopes();
    } while (!work.empty());
  }

private:
  void markChunk(Chunk *c) {
    c = keptChunk(c);
    if (c->live)
      return;
    c->live = true;
    work.push_back(c);
  }

  void mark(const Target &t) {
    switch (t.kind) {
    case Target::Kind::Defined:
      markChunk(t.chunk);
      if (PathFunction *f = p.pathAt(t.chunk, t.offset))
        for (const Choice &choice : f->choices)
          markChunk(choice.entry.chunk);
      return;
    case Target::Kind::Unresolved:
      if (reported.insert(t.problem).second)
        error(t.problem);
      return;
    case Target::Kind::Import:
    case Target::Kind::None:
      return;
    }
  }

  void markUnit(uint64_t unit) {
    if (p.unitLive[unit])
      return;
    p.unitLive[unit] = true;
    auto it = withUnit.find(unit);
    if (it != withUnit.end())
      for (Chunk *c : it->second)
        markChunk(c);
  }

  void drain() {
    while (!work.empty()) {
      Chunk *c = work.back();
      work.pop_back();
      markUnit(c->unit);
      for (const nos_relocation &r : c->relocations)
        mark(targetOf(*c, r));
    }
  }

  /// 残った関数を記録する巻き戻しの記録の、スコープの表を残す
  void markUnwindScopes() {
    for (ObjectInput *o : p.objects)
      for (Chunk &c : o->chunks) {
        if (c.kind() != NOS_CHUNK_UNWIND || !p.unitLive[c.unit])
          continue;
        uint64_t stride = c.raw->entry_bytes;
        // 記録ごとの start の相手と scope の相手
        std::map<uint64_t, const Target *> start, scope;
        for (const nos_relocation &r : c.relocations) {
          uint64_t field = r.offset % stride;
          if (field == offsetof(nos_obj_unwind, start))
            start[r.offset / stride] = &targetOf(c, r);
          else if (field == offsetof(nos_obj_unwind, scope))
            scope[r.offset / stride] = &targetOf(c, r);
        }
        for (auto &[record, s] : scope) {
          auto it = start.find(record);
          if (it == start.end() || !it->second->isDefined())
            continue;
          // REPEATABLE で捨てた CODE 塊の巻き戻し記録は使わない。
          if (it->second->chunk->kept)
            continue;
          if (it->second->chunk->live)
            mark(*s);
        }
      }
  }

  Partition &p;
  std::map<uint64_t, std::vector<Chunk *>> withUnit;
  std::vector<Chunk *> work;
  std::set<std::string> reported;
};

} // namespace

void markLive(Partition &p) { Marker(p).run(); }

} // namespace lld::nos
