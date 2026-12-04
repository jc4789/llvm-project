//===- Common.cpp ---------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 全部のアーキテクチャーで bytes と参照先が同じ塊を、一つにまとめる（docs/nos.md の 2 章、3.2）。まとめた塊は共通の
// 領域に置き、どのアーキテクチャーでもイメージの先頭から同じ位置にあるので、その中の番地の補正も同じになる。
//
// 塊を、中身、名前、書き換えの項と、項の相手の組で分け、分けた組が変わらなくなるまで、相手の組で分け直す。どの
// アーキテクチャーからもちょうど一つずつの塊を持ち、全部の項の相手がまとめた塊か、どのアーキテクチャーでも同じ物
// （インポート、thread_index の語）である組を、まとめる。
//
//===----------------------------------------------------------------------===//

#include "Common.h"
#include "Symbols.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/DenseMap.h"
#include <map>

using namespace llvm;

namespace lld::nos {

namespace {

bool commonTableChunk(const Chunk &c) {
  const nos_table_rule *rule = nos_rule_table(c.raw->table);
  return (rule->flags & NOS_TABLE_RULE_COMMON) &&
         !(rule->flags & NOS_TABLE_RULE_ARCHITECTURE);
}

/// まとめられる種類の塊。CODE は必ずアーキテクチャーを持ち、アーキテクチャーごとの表の塊は、その表に入る
bool candidateKind(const Chunk &c, bool threads) {
  switch (c.kind()) {
  case NOS_CHUNK_CONSTANT:
    return !c.isTable() || commonTableChunk(c);
  case NOS_CHUNK_DATA:
  case NOS_CHUNK_ZERO:
    return true;
  case NOS_CHUNK_THREAD_DATA:
  case NOS_CHUNK_THREAD_ZERO:
    return threads;
  default:
    return false;
  }
}

class Grouper {
public:
  explicit Grouper(bool threads) {
    for (const std::unique_ptr<Partition> &p : ctx.partitions)
      for (ObjectInput *o : p->objects)
        for (Chunk &c : o->chunks)
          if (c.live && !c.kept && candidateKind(c, threads)) {
            id[&c] = members.size();
            members.push_back(&c);
          }
  }

  /// 組を決め、まとめる組の塊の common を代表に向ける。まとめないスレッドごとのデータの塊があれば false。
  bool run() {
    std::vector<uint64_t> cls = staticClasses();
    uint64_t count = 0;
    for (;;) {
      uint64_t next = refine(cls);
      if (next == count)
        break;
      count = next;
    }
    std::vector<bool> merged = mergeable(cls, count);
    for (uint64_t k = 0; k < count; ++k) {
      if (!merged[k])
        continue;
      Chunk *rep = nullptr;
      for (Chunk *c : byClass[k])
        if (!rep || c->file->partition->index < rep->file->partition->index)
          rep = c;
      for (Chunk *c : byClass[k])
        c->common = rep;
    }
    bool threadsSplit = false;
    for (Chunk *c : members)
      if (c->isThread() && !c->common)
        threadsSplit = true;
    return !threadsSplit;
  }

  void clear() {
    for (Chunk *c : members)
      c->common = nullptr;
  }

private:
  /// 書き換えの項の相手のうち、アーキテクチャーごとに違う塊を指す物の番号（組の番号と重ならない）
  uint64_t outsider(const Chunk *c) {
    auto [it, inserted] = outsiders.try_emplace(c, outsiders.size());
    return it->second;
  }

  /// 中身、名前、書き換えの項の、相手を除いた組
  std::vector<uint64_t> staticClasses() {
    std::map<std::string, uint64_t> sigs;
    std::vector<uint64_t> cls(members.size());
    for (uint64_t i = 0; i < members.size(); ++i) {
      const Chunk &c = *members[i];
      const nos_chunk &r = *c.raw;
      std::string s;
      auto word = [&](uint64_t v) { s.append(reinterpret_cast<const char *>(&v), 8); };
      for (uint64_t v : {r.kind, r.flags, r.align, r.bytes, r.table, r.entry_bytes})
        word(v);
      word(c.data.size());
      s.append(reinterpret_cast<const char *>(c.data.data()), c.data.size());
      // 塊の中に定義する IMAGE の名前（同じ名前の物どうしだけをまとめる）
      for (uint64_t y = 0; y < c.file->symbols.size(); ++y) {
        const nos_symbol &sym = c.file->symbols[y];
        if (!(sym.flags & NOS_SYM_DEFINED) || sym.chunk != c.index ||
            sym.scope != NOS_SCOPE_IMAGE)
          continue;
        object::NOSKey k = c.file->key(y);
        word(sym.offset);
        word(sym.flags);
        word(k.Name.size());
        s += k.Name;
        word(k.Shape.size());
        s += k.Shape;
      }
      for (const nos_relocation &rel : c.relocations) {
        word(rel.offset);
        word(rel.kind);
        word(rel.addend);
        const Target &t = targetOf(c, rel);
        word(static_cast<uint64_t>(t.kind));
        if (t.isImport()) {
          word(t.import->id.size());
          s += t.import->id;
        }
      }
      cls[i] = sigs.try_emplace(std::move(s), sigs.size()).first->second;
    }
    return cls;
  }

  /// 相手の組で分け直し、組の数を返す
  uint64_t refine(std::vector<uint64_t> &cls) {
    std::map<std::vector<uint64_t>, uint64_t> sigs;
    std::vector<uint64_t> next(members.size());
    for (uint64_t i = 0; i < members.size(); ++i) {
      const Chunk &c = *members[i];
      std::vector<uint64_t> s = {cls[i]};
      for (const nos_relocation &rel : c.relocations) {
        const Target &t = targetOf(c, rel);
        if (!t.isDefined())
          continue;
        Chunk *to = keptChunk(t.chunk);
        auto it = id.find(to);
        if (it != id.end()) {
          s.push_back(0);
          s.push_back(cls[it->second]);
        } else {
          s.push_back(1);
          s.push_back(outsider(to));
        }
        s.push_back(t.offset);
      }
      next[i] = sigs.try_emplace(std::move(s), sigs.size()).first->second;
    }
    cls = std::move(next);
    byClass.assign(sigs.size(), {});
    for (uint64_t i = 0; i < members.size(); ++i)
      byClass[cls[i]].push_back(members[i]);
    return sigs.size();
  }

  /// どのアーキテクチャーからも一つずつで、全部の相手がまとめる組の塊である組
  std::vector<bool> mergeable(const std::vector<uint64_t> &cls, uint64_t count) {
    uint64_t partitions = ctx.partitions.size();
    std::vector<bool> merged(count, false);
    for (uint64_t k = 0; k < count; ++k) {
      std::vector<uint64_t> per(partitions, 0);
      for (Chunk *c : byClass[k])
        per[c->file->partition->index]++;
      merged[k] = all_of(per, [](uint64_t n) { return n == 1; });
    }
    for (bool changed = true; changed;) {
      changed = false;
      for (uint64_t k = 0; k < count; ++k) {
        if (!merged[k])
          continue;
        const Chunk &c = *byClass[k].front();
        for (const nos_relocation &rel : c.relocations) {
          const Target &t = targetOf(c, rel);
          if (!t.isDefined())
            continue;
          auto it = id.find(keptChunk(t.chunk));
          if (it == id.end() || !merged[cls[it->second]]) {
            merged[k] = false;
            changed = true;
            break;
          }
        }
      }
    }
    return merged;
  }

  std::vector<Chunk *> members;
  DenseMap<const Chunk *, uint64_t> id;
  DenseMap<const Chunk *, uint64_t> outsiders;
  std::vector<std::vector<Chunk *>> byClass;
};

} // namespace

bool threadsCommon = false;

void findCommonChunks() {
  // アーキテクチャーが一つなら、どの塊も全部のアーキテクチャーで同じである
  if (ctx.partitions.size() == 1) {
    for (ObjectInput *o : ctx.partitions.front()->objects)
      for (Chunk &c : o->chunks)
        if (c.live && !c.kept && candidateKind(c, true))
          c.common = &c;
    threadsCommon = true;
    return;
  }
  // スレッドごとのデータは、区画の形が一つなので、全部をまとめるか、全部をアーキテクチャーごとに置く
  {
    Grouper all(true);
    if (all.run()) {
      threadsCommon = true;
    } else {
      all.clear();
      Grouper rest(false);
      rest.run();
      threadsCommon = false;
    }
  }
  for (const std::unique_ptr<Partition> &p : ctx.partitions)
    for (ObjectInput *o : p->objects)
      for (Chunk &c : o->chunks)
        if (c.live && !c.kept && c.isTable() && commonTableChunk(c) && !c.common)
          error(c.describe() + "：共通の表 " + object::getNOSTableKindName(c.raw->table) +
                " の塊が、アーキテクチャーごとに違う");
}

} // namespace lld::nos
