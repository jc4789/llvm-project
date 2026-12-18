//===- Symbols.cpp --------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Symbols.h"
#include "Arch.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/STLExtras.h"
#include <algorithm>

using namespace llvm;
using namespace llvm::object;

namespace lld::nos {

namespace {


Target defined(Chunk *c, uint64_t offset, uint64_t flags,
               const Definition *d = nullptr) {
  Target t;
  t.kind = Target::Kind::Defined;
  t.chunk = c;
  t.offset = offset;
  t.flags = flags;
  t.definition = d;
  return t;
}

Target unresolved(const Twine &problem) {
  Target t;
  t.kind = Target::Kind::Unresolved;
  t.problem = problem.str();
  return t;
}

constexpr uint64_t declarationFlags = NOS_SYM_FUNCTION | NOS_SYM_THREAD;

Import *intern(const ObjectInput &o, uint64_t symbol) {
  NOSKey key = o.key(symbol);
  StringRef library = o.importLibrary(symbol);
  bool optional = o.importOptional(symbol);
  std::string id = (library + "\xff" + key.Name + "\xff" + key.Shape + "\xff" +
                    (optional ? "1" : "0"))
                       .str();
  std::unique_ptr<Import> &slot = ctx.imports[id];
  if (!slot) {
    slot = std::make_unique<Import>();
    slot->id = id;
    slot->library = library;
    slot->key = key;
    slot->optional = optional;
  }
  return slot.get();
}

/// 名前 b（オブジェクト fb）が、名前 a（オブジェクト fa）と同じ物を指すか。局所の名前は、それぞれのオブジェクトの中の物で、
/// 比べられないので、どちらも局所であることだけを見る。
bool sameReference(const ObjectInput &fa, uint64_t a, const ObjectInput &fb,
                   uint64_t b) {
  if (a == NOS_NO_INDEX || b == NOS_NO_INDEX)
    return a == b;
  const nos_symbol &ya = fa.symbols[a], &yb = fb.symbols[b];
  if (ya.scope != yb.scope)
    return false;
  if (ya.scope == NOS_SCOPE_LOCAL)
    return true;
  NOSKey ka = fa.key(a), kb = fb.key(b);
  if (ka.Name != kb.Name)
    return false;
  if (!ka.Shape.empty() && !kb.Shape.empty() && ka.Shape != kb.Shape)
    return false;
  bool ia = ya.flags & NOS_SYM_IMPORT, ib = yb.flags & NOS_SYM_IMPORT;
  if (ia != ib)
    return false;
  return !ia || (fa.importLibrary(a) == fb.importLibrary(b) &&
                 fa.importOptional(a) == fb.importOptional(b));
}

/// 同じ (name, shape) の REPEATABLE の定義が、同じ大きさ、中身、書き換えの項を持つか（docs/nos.md の 5.2）。
bool sameRepeatable(const Chunk &a, const Chunk &b) {
  const nos_chunk &ra = *a.raw, &rb = *b.raw;
  if (ra.kind != rb.kind || ra.flags != rb.flags || ra.align != rb.align ||
      ra.bytes != rb.bytes || ra.table != rb.table ||
      ra.entry_bytes != rb.entry_bytes || a.data != b.data ||
      a.features != b.features || a.relocations.size() != b.relocations.size())
    return false;
  for (uint64_t i = 0; i < a.relocations.size(); ++i) {
    const nos_relocation &x = a.relocations[i], &y = b.relocations[i];
    if (x.offset != y.offset || x.kind != y.kind || x.addend != y.addend ||
        !sameReference(*a.file, x.symbol, *b.file, y.symbol))
      return false;
  }
  return true;
}

void define(Partition &p, ObjectInput &o, uint64_t i) {
  const nos_symbol &y = o.symbols[i];
  Chunk *c = &o.chunks[y.chunk];
  NOSKey key = o.key(i);
  std::vector<std::unique_ptr<Definition>> &defs = p.definitions[key.Name];
  for (const std::unique_ptr<Definition> &d : defs) {
    if (d->key.Shape != key.Shape)
      continue;
    const nos_symbol &prior = d->file->symbols[d->symbol];
    bool repeatable = (y.flags & NOS_SYM_REPEATABLE) &&
                      (prior.flags & NOS_SYM_REPEATABLE);
    if (!repeatable) {
      error("「" + key.Name + "」の定義が二つある：" + d->file->path + " と " +
            o.path);
      return;
    }
    Chunk *keep = keptChunk(d->chunk);
    // C++ のインライン関数・テンプレート実体（CODE）は、翻訳単位ごとのインライン展開や
    // 最適化で機械語の大きさと中身が変わり得る（docs/nos.md 5.2）。旗と種類の一致を
    // 確かめて一つを残し、データの塊（vtable・型の記録等）は中身の一致も確かめる。
    // 同じイメージ内で extern template 宣言側の非 EXPORT と明示的実体化側の EXPORT が
    // 合流する時は、イメージ全体として EXPORT（と GATE）を引き継ぐ。双方に EXPORT が
    // ある場合は GATE の一致を求める。
    bool bothExport = (d->flags & NOS_SYM_EXPORT) && (y.flags & NOS_SYM_EXPORT);
    bool gateMismatch =
        bothExport && ((d->flags & NOS_SYM_GATE) != (y.flags & NOS_SYM_GATE));
    bool mismatch = ((y.flags ^ d->flags) & declarationFlags) != 0 ||
                    gateMismatch || c->kind() != keep->kind() ||
                    (c->kind() != NOS_CHUNK_CODE &&
                     (y.offset != d->offset || !sameRepeatable(*keep, *c)));
    if (mismatch) {
      error("REPEATABLE の「" + key.Name + "」の定義が、" + d->file->path +
            " と " + o.path + " で違う（大きさ、中身、書き換えの項、旗）");
      return;
    }
    if (y.flags & NOS_SYM_EXPORT)
      d->flags |= y.flags & (NOS_SYM_EXPORT | NOS_SYM_GATE);
    if (c != keep) {
      if (c->kept && keptChunk(c) != keep) {
        error(c->describe() + "：REPEATABLE の定義が、別の塊の定義と組になる");
        return;
      }
      c->kept = keep;
    }
    o.targets[i] = defined(keep, d->offset, d->flags, d.get());
    return;
  }
  auto d = std::make_unique<Definition>();
  d->key = key;
  d->chunk = c;
  d->offset = y.offset;
  d->flags = y.flags;
  d->file = &o;
  d->symbol = i;
  o.targets[i] = defined(c, y.offset, y.flags, d.get());
  defs.push_back(std::move(d));
}

/// 参照 want を、名前の定義の並び defs に結ぶ（docs/nos.md の 3.4 と 5.2 の決まり：双方が形を持てば形が同じ物だけ。どちらか
/// が形の無い印なら、同じ名前の定義が一つの時だけ）。
const Definition *
match(const std::vector<std::unique_ptr<Definition>> &defs, const NOSKey &want,
      std::string &problem) {
  if (!want.Shape.empty())
    for (const std::unique_ptr<Definition> &d : defs)
      if (d->key.Shape == want.Shape)
        return d.get();
  bool shapeless = want.Shape.empty() ||
                   any_of(defs, [](const std::unique_ptr<Definition> &d) {
                     return d->key.Shape.empty();
                   });
  if (!shapeless) {
    problem = "の定義はあるが、呼び出しの形の印が違う";
    return nullptr;
  }
  if (defs.size() > 1) {
    problem = "の定義が形の違う物で複数あり、形の無い印からは一つに決まらない";
    return nullptr;
  }
  return defs.front().get();
}

void reference(Partition &p, ObjectInput &o, uint64_t i) {
  const nos_symbol &y = o.symbols[i];
  NOSKey key = o.key(i);
  auto it = p.definitions.find(key.Name);
  if (it == p.definitions.end() || it->second.empty()) {
    o.targets[i] = unresolved(describeSymbol(o, i) +
                              " の定義が、アーキテクチャー " + p.architecture +
                              " のオブジェクトに無い（イメージの外の名前は、インポートの印を持つ）");
    return;
  }
  std::string problem;
  const Definition *d = match(it->second, key, problem);
  if (!d) {
    o.targets[i] = unresolved(describeSymbol(o, i) + " " + problem);
    return;
  }
  if ((y.flags ^ d->flags) & declarationFlags) {
    o.targets[i] = unresolved(
        describeSymbol(o, i) + " の宣言と、" + d->file->path +
        " の定義で、関数かデータか、スレッドごとのデータかが食い違う");
    return;
  }
  o.targets[i] = defined(d->chunk, d->offset, d->flags, d);
}

/// エクスポートの印を持つ名前 name を、このイメージのエクスポートにするか（--exports= が無ければ全部）。
bool exportsName(StringRef name) {
  return !ctx.arg.hasExports || ctx.exportNames.contains(name);
}

void addForward(Partition &p, const ObjectInput &o, uint64_t i) {
  NOSKey key = o.key(i);
  StringRef library = o.importLibrary(i);
  for (const ForwardEntry &f : p.forwards) {
    if (f.key != key)
      continue;
    if (f.library != library)
      error("転送の「" + key.Name + "」の先が二つある：「" + f.library +
            "」と「" + library + "」");
    return;
  }
  p.forwards.push_back({key, library});
}

void collectPaths(Partition &p, ObjectInput &o) {
  for (const nos_obj_path &pp : o.paths) {
    const nos_symbol &base = o.symbols[pp.base];
    if (!(base.flags & NOS_SYM_DEFINED)) {
      error(o.path + "：道の基の名前 " + describeSymbol(o, pp.base) +
            " が、このオブジェクトで定義されていない");
      continue;
    }
    Chunk *bc = &o.chunks[base.chunk];
    // 捨てた REPEATABLE の定義の道は、残した定義のオブジェクトが同じ並びを持つ
    if (bc->kept)
      continue;
    PathFunction &f = p.paths[{bc, base.offset}];
    if (!f.chunk) {
      f.chunk = bc;
      f.offset = base.offset;
    }
    const Target &entry = o.targets[pp.entry];
    if (!entry.isDefined() || entry.chunk->kind() != NOS_CHUNK_CODE) {
      error(o.path + "：道の入口 " + describeSymbol(o, pp.entry) +
            " が、このイメージの CODE の塊の定義でない");
      continue;
    }
    Choice choice;
    choice.entry = entry;
    choice.features = o.features(pp.feature_first, pp.feature_count);
    choice.cpu = o.file.text(pp.cpu, pp.cpu_bytes);
    const Chunk &ec = *keptChunk(entry.chunk);
    if (!(ec.raw->flags & NOS_CHUNK_ASSUMED))
      error(ec.describe() + "：道の入口の塊が旗 ASSUMED を持たない（docs/nos.md の 5.1）");
    if (!std::includes(choice.features.begin(), choice.features.end(),
                       ec.features.begin(), ec.features.end()))
      error(ec.describe() + "：道の入口の命令が、道の条件に無い機能を要る");
    f.choices.push_back(std::move(choice));
  }
}

} // namespace

std::string Import::describe() const {
  return "「" + library.str() + "」の「" + key.Name.str() + "」";
}

PathFunction *Partition::pathAt(const Chunk *c, uint64_t offset) {
  auto it = paths.find({keptChunk(const_cast<Chunk *>(c)), offset});
  return it == paths.end() ? nullptr : &it->second;
}

void makePartitions() {
  std::map<StringRef, std::vector<ObjectInput *>> byArch;
  for (const std::unique_ptr<ObjectInput> &o : ctx.objects)
    byArch[o->architecture].push_back(o.get());
  // std::map の StringRef の順は byte の昇順（docs/nos.md の 3.11 の ARCHITECTURES の並び）
  for (auto &[name, objects] : byArch) {
    auto p = std::make_unique<Partition>();
    p->architecture = name;
    p->arch = findArch(name);
    p->index = ctx.partitions.size();
    p->objects = objects;
    p->unitLive.assign(ctx.units, false);
    for (ObjectInput *o : objects) {
      o->partition = p.get();
      p->branchTargets &= o->branchTargets;
    }
    ctx.partitions.push_back(std::move(p));
  }
}

void resolveSymbols(Partition &p) {
  for (ObjectInput *o : p.objects) {
    for (uint64_t i = 0; i < o->symbols.size(); ++i) {
      const nos_symbol &y = o->symbols[i];
      if (y.flags & NOS_SYM_DEFINED) {
        if (y.scope == NOS_SCOPE_LOCAL)
          o->targets[i] = defined(&o->chunks[y.chunk], y.offset, y.flags);
        else
          define(p, *o, i);
      } else if (y.flags & NOS_SYM_IMPORT) {
        if (y.flags & NOS_SYM_THREAD) {
          error(describeSymbol(*o, i) +
                "：スレッドごとのデータは、イメージの外から取り込めない");
          continue;
        }
        Target t;
        t.kind = Target::Kind::Import;
        t.import = intern(*o, i);
        t.flags = y.flags;
        o->targets[i] = t;
        if ((y.flags & NOS_SYM_EXPORT) && exportsName(o->key(i).Name))
          addForward(p, *o, i);
      }
    }
  }
  for (ObjectInput *o : p.objects)
    for (uint64_t i = 0; i < o->symbols.size(); ++i)
      if (!(o->symbols[i].flags & (NOS_SYM_DEFINED | NOS_SYM_IMPORT)))
        reference(p, *o, i);

  for (auto &entry : p.definitions)
    for (const std::unique_ptr<Definition> &d : entry.second) {
      if (!(d->flags & NOS_SYM_EXPORT) || !exportsName(d->key.Name))
        continue;
      if (d->flags & NOS_SYM_THREAD) {
        error("「" + d->key.Name + "」（" + d->file->path +
              "）：スレッドごとのデータはエクスポートできない");
        continue;
      }
      p.exports.push_back(
          {d->key, (d->flags & NOS_SYM_GATE) ? NOS_EXPORT_GATE : 0, d.get()});
    }
  llvm::sort(p.exports, [](const ExportEntry &a, const ExportEntry &b) {
    return a.key < b.key;
  });
  llvm::sort(p.forwards, [](const ForwardEntry &a, const ForwardEntry &b) {
    return a.key < b.key;
  });
  for (const ForwardEntry &f : p.forwards) {
    auto it = llvm::lower_bound(p.exports, f.key,
                                [](const ExportEntry &e, const NOSKey &k) {
                                  return e.key < k;
                                });
    if (it != p.exports.end() && it->key == f.key)
      error("「" + f.key.Name + "」が、エクスポートと転送の両方にある");
  }
  // プログラム（実行ファイル）はエクスポートを持たず、転送はライブラリーだけが持つ。ほかのコードが呼ぶ物は .NLIB に
  // 置く（Nocturne の docs/nos.md の 3.1、3.5）。
  if (ctx.arg.kind == OutputKind::Program)
    for (const ExportEntry &e : p.exports)
      error("「" + e.key.Name + "」（" + e.definition->file->path +
            "）：プログラム（実行ファイル）はエクスポートを持たない。ほかのコードが呼ぶ物は .NLIB に置く");
  if (ctx.arg.kind != OutputKind::Library)
    for (const ForwardEntry &f : p.forwards)
      error("「" + f.key.Name + "」：転送はライブラリー（.NLIB）だけが持つ");

  for (ObjectInput *o : p.objects)
    collectPaths(p, *o);
  for (auto &[key, f] : p.paths) {
    Choice base;
    base.entry = defined(f.chunk, f.offset, NOS_SYM_FUNCTION);
    f.choices.push_back(std::move(base));
  }

  if (ctx.arg.hasEntry) {
    auto it = p.definitions.find(ctx.arg.entry);
    if (it == p.definitions.end() || it->second.empty()) {
      error("入口「" + ctx.arg.entry + "」の定義が、アーキテクチャー " +
            p.architecture + " のオブジェクトに無い");
    } else if (it->second.size() > 1) {
      error("入口「" + ctx.arg.entry + "」の定義が、形の違う物で複数ある");
    } else {
      const Definition &d = *it->second.front();
      if (keptChunk(d.chunk)->kind() != NOS_CHUNK_CODE)
        error("入口「" + ctx.arg.entry + "」が CODE の塊に無い");
      p.entry = defined(d.chunk, d.offset, d.flags, &d);
    }
  }
}

void checkSameInterface() {
  const Partition &first = *ctx.partitions.front();
  for (const std::unique_ptr<Partition> &p : ctx.partitions) {
    auto exportDiffers = [&](const ExportEntry &a, const ExportEntry &b) {
      return a.key != b.key || a.flags != b.flags;
    };
    if (p->exports.size() != first.exports.size() ||
        !std::equal(p->exports.begin(), p->exports.end(), first.exports.begin(),
                    [&](const ExportEntry &a, const ExportEntry &b) {
                      return !exportDiffers(a, b);
                    }))
      error("アーキテクチャー " + p->architecture + " と " + first.architecture +
            " のエクスポートの並び（名前、形、旗 GATE）が違う（docs/nos.md の 2 章）");
    if (p->forwards.size() != first.forwards.size() ||
        !std::equal(p->forwards.begin(), p->forwards.end(),
                    first.forwards.begin(),
                    [](const ForwardEntry &a, const ForwardEntry &b) {
                      return a.key == b.key && a.library == b.library;
                    }))
      error("アーキテクチャー " + p->architecture + " と " + first.architecture +
            " の転送の並びが違う（docs/nos.md の 2 章）");
  }
}

const Target &targetOf(const Chunk &c, const nos_relocation &r) {
  static const Target none;
  if (r.symbol == NOS_NO_INDEX)
    return none;
  return c.file->targets[r.symbol];
}

bool checkImport(Import &import) {
  if (import.checked)
    return import.valid;
  import.checked = true;
  for (const std::unique_ptr<LibraryInput> &lib : ctx.libraries)
    if (lib->name == import.library)
      import.lib = lib.get();
  if (!import.lib) {
    error("インポート " + import.describe() + "：ライブラリー「" +
          import.library + "」が入力に無い");
    return false;
  }
  uint64_t want = ctx.arg.kind == OutputKind::Driver ? NOS_KIND_KERNEL
                                                     : NOS_KIND_LIBRARY;
  if (import.lib->file.kind() != want) {
    error("インポート " + import.describe() + "：" + import.lib->path + " は " +
          getNOSKindName(import.lib->file.kind()) + " で、この出力のインポートの相手は " +
          getNOSKindName(want));
    return false;
  }
  nos_match m = import.lib->file.matchExport(import.key);
  switch (m.kind) {
  case NOS_MATCH_EXPORT:
  case NOS_MATCH_FORWARD:
    import.valid = true;
    break;
  case NOS_MATCH_NONE:
    import.valid = import.optional;
    if (!import.valid)
      error("インポート " + import.describe() + "：" + import.lib->path +
            " がこの名前をエクスポートしない");
    break;
  case NOS_MATCH_SHAPE:
    error("インポート " + import.describe() + "：" + import.lib->path +
          " のエクスポートと、呼び出しの形の印が違う");
    break;
  case NOS_MATCH_AMBIGUOUS:
    error("インポート " + import.describe() + "：" + import.lib->path +
          " に同じ名前のエクスポートが複数あり、形の無い印からは一つに決まらない");
    break;
  }
  return import.valid;
}

} // namespace lld::nos
