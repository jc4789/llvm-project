//===- Image.cpp ----------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// イメージ（.NOS、.NLIB、.NDRV、.NKRN）を書く（docs/nos.md の 3 章）。アーキテクチャーごとに解いた名前と届く塊から、
// 全部のアーキテクチャーを持つ一つのファイルを組む：共通の領域に、全部のアーキテクチャーで同じ塊（Common.cpp）と共通の
// 表を、アーキテクチャーごとの領域に、コードとアーキテクチャーごとの表を置く。書いた後に、読み手で確かめ直す。
//
// ファイルの並び：共通の CONSTANT（頭、表の一覧、共通の表）、共通の BOUND（インポートの語、thread_index）、共通の DATA、
// DATA_BOUND、アーキテクチャーごとの CODE、CONSTANT、BOUND（道の語）、DATA、DATA_BOUND、マップしない表と添付の中身。
// ZERO の領域は、中身を持つ領域の後ろの位置に置く。
//
//===----------------------------------------------------------------------===//

#include "Image.h"
#include "Arch.h"
#include "Common.h"
#include "Debug.h"
#include "Output.h"
#include "Symbols.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/BLAKE3.h"
#include "llvm/Support/Format.h"
#include <algorithm>
#include <deque>
#include <map>
#include <set>

using namespace llvm;
using namespace llvm::object;

namespace lld::nos {

namespace {

constexpr uint64_t commonArch = NOS_NO_INDEX;


/// イメージの中の位置（置いた後）
uint64_t positionOf(Chunk *c, uint64_t offset) {
  c = placed(c);
  if (c->isTable()) {
    uint64_t stride = c->raw->entry_bytes;
    return c->piece->position + c->entryPositions[offset / stride] + offset % stride;
  }
  return c->piece->position + c->pieceOffset + offset;
}


struct Region {
  uint64_t kind = 0;
  uint64_t architecture = commonArch;
  /// 先に置く物（頭、表、語）と、塊とテンプレート
  std::vector<Piece *> head;
  std::vector<Piece *> body;
  uint64_t offset = 0;
  uint64_t bytes = 0;
  uint64_t align = 1;
  uint64_t addressMap = 0;
  std::vector<uint8_t> bitmap;
};

/// インポートの語。chunk が nullptr ならコードが読む語（Import::word）
struct ImportItem {
  Import *import = nullptr;
  Chunk *chunk = nullptr;
  uint64_t offset = 0;
  uint64_t addend = 0;
  bool relative = false;

  bool operator==(const ImportItem &o) const {
    return import == o.import && chunk == o.chunk && offset == o.offset &&
           addend == o.addend && relative == o.relative;
  }
};

/// 道の語。chunk が nullptr ならコードとエクスポートが読む語（PathFunction::word）
struct PathWord {
  PathFunction *function = nullptr;
  Chunk *chunk = nullptr;
  uint64_t offset = 0;
};

struct UnwindRecord {
  Chunk *code = nullptr;
  uint64_t start = 0;
  uint64_t length = 0;
  /// スコープの表（無ければ chunk が nullptr）
  Chunk *scope = nullptr;
  uint64_t scopeOffset = 0;
  /// frame と保たれるレジスターの語
  std::vector<uint64_t> frame;
};

/// スレッドごとのデータのテンプレート（docs/nos.md の 3.6）
struct Template {
  Piece piece;
  std::vector<Chunk *> chunks;
  uint64_t fileBytes = 0;
  uint64_t totalBytes = 0;
  uint64_t align = 1;
  bool bound = false;
};

/// 一つのアーキテクチャーの出力
struct Part {
  Partition *p = nullptr;
  std::vector<ImportItem> imports;
  std::vector<PathWord> pathWords;
  std::vector<PathFunction *> codePaths;
  std::map<uint64_t, std::vector<Chunk *>> tables;
  std::vector<UnwindRecord> unwind;
  std::vector<StringRef> features;
  std::vector<StringRef> libraries;
  bool threadIndex = false;
  bool hasThreads = false;
  Template *tls = nullptr;
};

class ImageWriter {
public:
  void run();

private:
  void analyze(Part &part);
  void analyzeRelocation(Part &part, Chunk &c, const nos_relocation &r);
  void collectUnwind(Part &part);
  void collectAttached();
  void checkLanguages(Part &part);
  void buildLibraries();
  void createWords();
  void assignRegions();
  void addStrings();
  void buildTables(bool final);
  void placeTables();
  void measure(Region &r);
  uint64_t regionAlign(const Region &r);
  uint64_t largestPage(uint64_t architecture);
  void layout();
  void writeContent();
  void applyRelocations(Chunk &c, uint64_t at);
  void writeIdentity();

  Region &region(uint64_t kind, uint64_t architecture);
  Piece *newPiece(uint64_t bytes, uint64_t align) {
    pieces.push_back({bytes, align, 0});
    return &pieces.back();
  }
  OutTable &table(uint64_t kind, uint64_t architecture, uint64_t entryBytes);
  void tableChunks(Part &part, uint64_t kind, uint64_t architecture, bool final);
  std::vector<Template *> templates();

  std::vector<Part> parts;
  std::deque<Piece> pieces;
  std::deque<Template> templateStore;
  std::map<std::pair<uint64_t, uint64_t>, std::unique_ptr<Region>> regionMap;
  std::vector<Region *> regions;
  std::set<std::pair<Chunk *, uint64_t>> relocated;
  std::set<Chunk *> bound;
  std::map<std::string, Import *> codeImports;
  Piece *threadIndexWord = nullptr;
  Template *commonTls = nullptr;
  bool importsCommon = true;
  std::vector<StringRef> forwardLibraries;
  std::vector<Attached> attached;

  StringsBuilder strings;
  ShapesBuilder shapes;
  NamesBuilder names{strings};
  uint64_t stringsFrozen = 0;
  std::map<std::pair<uint64_t, uint64_t>, std::unique_ptr<OutTable>> tableMap;
  Piece headPiece;
  std::vector<OutTable *> unmapped;
  std::vector<Piece *> attachedPieces;
  uint64_t contentEnd = 0;
  uint64_t fileEnd = 0;
  std::vector<uint8_t> out;
  BLAKE3Result<32> debugId = {};
};

Region &ImageWriter::region(uint64_t kind, uint64_t architecture) {
  std::unique_ptr<Region> &r = regionMap[{kind, architecture}];
  if (!r) {
    r = std::make_unique<Region>();
    r->kind = kind;
    r->architecture = architecture;
  }
  return *r;
}

OutTable &ImageWriter::table(uint64_t kind, uint64_t architecture,
                             uint64_t entryBytes) {
  std::unique_ptr<OutTable> &t = tableMap[{kind, architecture}];
  if (!t)
    t = std::make_unique<OutTable>(kind, architecture, entryBytes);
  return *t;
}

// ---- 調べる ----

void ImageWriter::analyze(Part &part) {
  Partition &p = *part.p;
  uint64_t files = NOS_FILES(static_cast<uint64_t>(ctx.arg.kind));
  for (ObjectInput *o : p.objects)
    for (Chunk &c : o->chunks) {
      if (!c.live)
        continue;
      if (c.kind() == NOS_CHUNK_ATTACHED) {
        if (!c.relocations.empty())
          error(c.describe() + "：添付の塊は書き換えの項を持てない");
        continue;
      }
      if (c.isTable()) {
        const nos_table_rule *rule = nos_rule_table(c.raw->table);
        if (!(rule->files & files)) {
          error(c.describe() + "：" + getNOSKindName(static_cast<uint64_t>(ctx.arg.kind)) +
                " は表 " + rule->name + " を持てない");
          continue;
        }
        if (c.raw->entry_bytes > rule->entry_bytes) {
          error(c.describe() + "：表 " + rule->name + " の項が、このリンカーの知る大きさより長い");
          continue;
        }
        part.tables[c.raw->table].push_back(&c);
      }
      if (c.isThread()) {
        if (!(nos_rule_table(NOS_TABLE_THREAD)->files & files)) {
          error(c.describe() + "：" + getNOSKindName(static_cast<uint64_t>(ctx.arg.kind)) +
                " はスレッドごとのデータを持てない");
          continue;
        }
        part.hasThreads = true;
      }
      for (const nos_relocation &r : c.relocations)
        analyzeRelocation(part, c, r);
    }
  for (const ExportEntry &e : p.exports)
    if (PathFunction *f = p.pathAt(e.definition->chunk, e.definition->offset))
      if (!is_contained(part.codePaths, f))
        part.codePaths.push_back(f);

  std::set<StringRef> features;
  for (ObjectInput *o : p.objects)
    for (Chunk &c : o->chunks)
      if (c.live && c.kind() == NOS_CHUNK_CODE && !(c.raw->flags & NOS_CHUNK_ASSUMED))
        features.insert(c.features.begin(), c.features.end());
  part.features.assign(features.begin(), features.end());
}

void ImageWriter::analyzeRelocation(Part &part, Chunk &c,
                                    const nos_relocation &r) {
  Partition &p = *part.p;
  const Target &t = targetOf(c, r);
  if (t.kind == Target::Kind::Unresolved)
    return; // MarkLive が誤りにした
  Chunk *pc = placed(&c);
  bool code = c.kind() == NOS_CHUNK_CODE;
  bool thread = c.isThread();
  bool threadsAllowed = ctx.arg.kind == OutputKind::Program ||
                        ctx.arg.kind == OutputKind::Library;
  auto fail = [&](const Twine &msg) { error(describeRelocation(c, r) + "：" + msg); };
  auto targetThread = [&] { return t.isDefined() && keptChunk(t.chunk)->isThread(); };
  auto needDefined = [&](bool wantThread) {
    if (t.isImport()) {
      fail("インポートは WORD_RELATIVE32、ABSOLUTE64、RELATIVE64 でだけ指せる（docs/nos.md の 5.4）");
      return false;
    }
    if (!t.isDefined()) {
      fail("相手の名前が無い");
      return false;
    }
    if (targetThread() != wantThread) {
      fail(wantThread ? "相手がスレッドごとのデータでない"
                      : "スレッドごとのデータは、この種類の書き換えで指せない");
      return false;
    }
    return true;
  };

  if (c.isTable()) {
    // 表の中の番地は、イメージの中の位置にする（docs/nos.md の 3.10、5.1）
    if (r.kind != NOS_RELOC_ABSOLUTE64 && r.kind != NOS_RELOC_IMAGE64)
      fail("表の塊の中の番地は ABSOLUTE64 か IMAGE64 で書く");
    else if (r.offset % 8)
      fail("表の欄が 8 byte に揃っていない");
    else
      needDefined(false);
    return;
  }

  switch (r.kind) {
  case NOS_RELOC_ABSOLUTE64:
    if (code) {
      fail("CODE の塊に番地の語は置けない");
      return;
    }
    if (r.offset % 8) {
      fail("番地の語が 8 byte に揃っていない（docs/nos.md の 3.3）");
      return;
    }
    if (t.isImport()) {
      checkImport(*t.import);
      part.imports.push_back({t.import, pc, r.offset, r.addend, false});
      bound.insert(pc);
      return;
    }
    if (!needDefined(false))
      return;
    if (PathFunction *f = p.pathAt(t.chunk, t.offset)) {
      if (r.addend)
        fail("道を持つ関数の番地に、加数は足せない");
      part.pathWords.push_back({f, pc, r.offset});
      bound.insert(pc);
      return;
    }
    relocated.insert({pc, r.offset});
    bound.insert(pc);
    return;
  case NOS_RELOC_RELATIVE64:
    if (t.isImport()) {
      if (code || thread) {
        fail("インポートの語は、CODE とスレッドごとのデータの中に置けない");
        return;
      }
      if (r.offset % 8) {
        fail("インポートの語が 8 byte に揃っていない");
        return;
      }
      checkImport(*t.import);
      part.imports.push_back({t.import, pc, r.offset, r.addend, true});
      bound.insert(pc);
      return;
    }
    [[fallthrough]];
  case NOS_RELOC_RELATIVE32:
    if (thread) {
      fail("スレッドごとのデータの初めの値は、場所に依る値を持てない");
      return;
    }
    needDefined(false);
    return;
  case NOS_RELOC_IMAGE64:
    needDefined(false);
    return;
  case NOS_RELOC_THREAD32:
  case NOS_RELOC_THREAD64:
    if (!threadsAllowed)
      fail("この出力の種類は、スレッドごとのデータを持てない");
    else
      needDefined(true);
    return;
  case NOS_RELOC_THREAD_DIRECT32:
    if (ctx.arg.kind != OutputKind::Program)
      fail("THREAD_DIRECT32 は、プログラムだけが持てる");
    else
      needDefined(true);
    return;
  case NOS_RELOC_WORD_RELATIVE32:
    if (thread) {
      fail("スレッドごとのデータの初めの値は、場所に依る値を持てない");
      return;
    }
    if (t.isImport()) {
      checkImport(*t.import);
      codeImports.try_emplace(t.import->id, t.import);
      if (!is_contained(part.imports, ImportItem{t.import}))
        part.imports.push_back({t.import});
      return;
    }
    if (t.isDefined())
      if (PathFunction *f = p.pathAt(t.chunk, t.offset)) {
        if (!is_contained(part.codePaths, f))
          part.codePaths.push_back(f);
        return;
      }
    fail("WORD_RELATIVE32 の相手は、インポートか、道を持つ関数（docs/nos.md の 5.4）");
    return;
  case NOS_RELOC_THREAD_INDEX_RELATIVE32:
    if (!threadsAllowed)
      fail("この出力の種類は、スレッドごとのデータを持てない");
    else
      part.threadIndex = true;
    return;
  default:
    fail("知らない書き換えの種類");
  }
}

void ImageWriter::collectUnwind(Part &part) {
  Partition &p = *part.p;
  uint64_t saved = p.arch->unwindSaved;
  uint64_t known = sizeof(nos_obj_unwind) + saved * 8;
  for (ObjectInput *o : p.objects)
    for (Chunk &c : o->chunks) {
      if (c.kind() != NOS_CHUNK_UNWIND || c.kept || !p.unitLive[c.unit])
        continue;
      uint64_t stride = c.raw->entry_bytes;
      if (stride > known) {
        error(c.describe() + "：巻き戻しの記録が、アーキテクチャー " + p.architecture +
              " の記録（" + Twine(known) + " byte）より長い");
        continue;
      }
      std::map<uint64_t, const nos_relocation *> starts, scopes;
      for (const nos_relocation &r : c.relocations) {
        uint64_t field = r.offset % stride;
        if ((r.kind != NOS_RELOC_IMAGE64 && r.kind != NOS_RELOC_ABSOLUTE64) ||
            (field != offsetof(nos_obj_unwind, start) &&
             field != offsetof(nos_obj_unwind, scope))) {
          error(describeRelocation(c, r) + "：巻き戻しの記録の書き換えの項は、start と scope の IMAGE64 だけ");
          continue;
        }
        (field == offsetof(nos_obj_unwind, start) ? starts : scopes)[r.offset / stride] = &r;
      }
      for (uint64_t k = 0; k < c.bytes() / stride; ++k) {
        const uint8_t *rec = c.data.data() + k * stride;
        auto s = starts.find(k);
        if (s == starts.end()) {
          error(c.describe() + "：巻き戻しの記録 " + Twine(k) +
                " の start が、書き換えの項で関数を指していない");
          continue;
        }
        const Target &st = targetOf(c, *s->second);
        if (!st.isDefined() || keptChunk(st.chunk)->kind() != NOS_CHUNK_CODE) {
          error(describeRelocation(c, *s->second) + "：巻き戻しの記録の start が CODE の塊を指していない");
          continue;
        }
        // REPEATABLE で捨てた CODE 塊に付く巻き戻し記録は捨てる。
        if (st.chunk->kept)
          continue;
        Chunk *codeChunk = st.chunk;
        if (!codeChunk->live)
          continue;
        UnwindRecord u;
        u.code = codeChunk;
        u.start = st.offset + s->second->addend;
        u.length = read64(rec + offsetof(nos_obj_unwind, length));
        if (u.length == 0 || u.start > codeChunk->bytes() ||
            u.length > codeChunk->bytes() - u.start) {
          error(c.describe() + "：巻き戻しの記録 " + Twine(k) + " の範囲が、関数の塊の外に出る");
          continue;
        }
        auto sc = scopes.find(k);
        if (sc != scopes.end()) {
          const Target &tt = targetOf(c, *sc->second);
          if (!tt.isDefined() || keptChunk(tt.chunk)->kind() != NOS_CHUNK_CONSTANT) {
            error(describeRelocation(c, *sc->second) + "：スコープの表は CONSTANT の塊に置く");
            continue;
          }
          u.scope = keptChunk(tt.chunk);
          u.scopeOffset = tt.offset + sc->second->addend;
        } else if (read64(rec + offsetof(nos_obj_unwind, scope)) != 0) {
          error(c.describe() + "：巻き戻しの記録 " + Twine(k) +
                " の scope が、書き換えの項でなく値を持つ");
          continue;
        }
        u.frame.assign(1 + saved, 0);
        for (uint64_t w = 0; w < (stride - offsetof(nos_obj_unwind, frame)) / 8; ++w)
          u.frame[w] = read64(rec + offsetof(nos_obj_unwind, frame) + w * 8);
        part.unwind.push_back(std::move(u));
      }
    }
}

void ImageWriter::collectAttached() {
  std::map<std::string, ArrayRef<uint8_t>> byName;
  auto add = [&](StringRef name, ArrayRef<uint8_t> data, const std::string &from) {
    auto [it, inserted] = byName.try_emplace(name.str(), data);
    if (!inserted && it->second != data)
      error("添付のデータ「" + name + "」が二つあり、中身が違う（" + from + "）");
  };
  for (const Attached &a : ctx.attachedFiles)
    add(a.name, a.data, "--attach");
  for (const Part &part : parts)
    for (ObjectInput *o : part.p->objects)
      for (Chunk &c : o->chunks)
        if (c.live && c.kind() == NOS_CHUNK_ATTACHED)
          add(o->file.text(c.raw->name, c.raw->name_bytes), c.data, c.describe());
  // std::map の std::string の順は byte の昇順（docs/nos.md の 3.9）
  for (auto &[name, data] : byName)
    attached.push_back({name, data});
}

void ImageWriter::checkLanguages(Part &part) {
  Partition &p = *part.p;
  std::map<uint64_t, std::string> marks;
  for (const std::unique_ptr<LibraryInput> &lib : ctx.libraries) {
    uint64_t a = lib->file.findArchitecture(p.architecture);
    if (a == NOS_NO_INDEX)
      continue;
    for (const nos_language &l : lib->file.table<nos_language>(NOS_TABLE_LANGUAGES, a)) {
      auto [it, inserted] = marks.try_emplace(l.mark, lib->path);
      if (!inserted)
        error("言語の印 " + Twine(l.mark) + " を持つライブラリーが二つある：" + it->second +
              " と " + lib->path + "（docs/nos.md の 3.8）");
    }
  }
  auto it = part.tables.find(NOS_TABLE_LANGUAGES);
  if (it == part.tables.end())
    return;
  for (Chunk *c : it->second)
    for (uint64_t k = 0; k < c->bytes() / c->raw->entry_bytes; ++k) {
      uint64_t mark = read64(c->data.data() + k * c->raw->entry_bytes);
      auto m = marks.find(mark);
      if (m != marks.end())
        error(c->describe() + "：言語の印 " + Twine(mark) + " を、入力の " + m->second +
              " も持つ（docs/nos.md の 3.8）");
    }
}

// ---- インポートの相手 ----

void ImageWriter::buildLibraries() {
  const Partition &first = *parts.front().p;
  std::set<StringRef> forwardSet;
  for (const ForwardEntry &f : first.forwards)
    forwardSet.insert(f.library);
  forwardLibraries.assign(forwardSet.begin(), forwardSet.end());
  // 転送の先も、インポートと同じに、入力のライブラリーがその名前を持つかを確かめる
  for (const ForwardEntry &f : first.forwards) {
    Import probe;
    probe.library = f.library;
    probe.key = f.key;
    probe.id = "forward";
    checkImport(probe);
  }

  auto libraryIndex = [](const Part &part, StringRef name) {
    return std::find(part.libraries.begin(), part.libraries.end(), name) -
           part.libraries.begin();
  };
  for (Part &part : parts) {
    std::set<StringRef> own;
    for (const ImportItem &i : part.imports)
      if (!forwardSet.count(i.import->library))
        own.insert(i.import->library);
    part.libraries = forwardLibraries;
    part.libraries.insert(part.libraries.end(), own.begin(), own.end());
    for (StringRef name : part.libraries)
      for (const std::unique_ptr<LibraryInput> &lib : ctx.libraries)
        if (lib->name == name &&
            lib->file.findArchitecture(part.p->architecture) == NOS_NO_INDEX)
          error(lib->path + "：アーキテクチャー " + part.p->architecture +
                " のコードを持たないので、そのアーキテクチャーのインポートの相手になれない");
    auto order = [&](const ImportItem &i) {
      return std::make_tuple(libraryIndex(part, i.import->library), i.import->id,
                             i.chunk != nullptr,
                             i.chunk ? i.chunk->file->order : 0,
                             i.chunk ? i.chunk->index : 0, i.offset, i.relative);
    };
    llvm::stable_sort(part.imports, [&](const ImportItem &a, const ImportItem &b) {
      return order(a) < order(b);
    });
  }
  for (const Part &part : parts)
    if (part.libraries != parts.front().libraries ||
        part.imports != parts.front().imports)
      importsCommon = false;
}

// ---- 語と領域 ----

void ImageWriter::createWords() {
  Region &commonBound = region(NOS_REGION_BOUND, commonArch);
  for (auto &[id, import] : codeImports) {
    import->word = newPiece(8, 8);
    commonBound.head.push_back(import->word);
  }
  bool threadIndex = any_of(parts, [](const Part &part) {
    return part.threadIndex ||
           (ctx.arg.kind == OutputKind::Library && part.hasThreads);
  });
  if (threadIndex) {
    threadIndexWord = newPiece(8, 8);
    commonBound.head.push_back(threadIndexWord);
  }
  for (Part &part : parts) {
    llvm::sort(part.codePaths, [](const PathFunction *a, const PathFunction *b) {
      return std::make_tuple(a->chunk->file->order, a->chunk->index, a->offset) <
             std::make_tuple(b->chunk->file->order, b->chunk->index, b->offset);
    });
    Region &bound = region(NOS_REGION_BOUND, part.p->index);
    for (PathFunction *f : part.codePaths) {
      f->word = newPiece(8, 8);
      bound.head.push_back(f->word);
    }
  }
}

void ImageWriter::assignRegions() {
  for (Part &part : parts) {
    Partition &p = *part.p;
    for (ObjectInput *o : p.objects)
      for (Chunk &c : o->chunks) {
        if (!c.live || c.isTable() || c.isThread() ||
            c.kind() == NOS_CHUNK_ATTACHED || placed(&c) != &c)
          continue;
        uint64_t arch = c.common ? commonArch : p.index;
        uint64_t kind = 0;
        switch (c.kind()) {
        case NOS_CHUNK_CODE:
          kind = NOS_REGION_CODE;
          break;
        case NOS_CHUNK_CONSTANT:
          kind = bound.count(&c) ? NOS_REGION_BOUND : NOS_REGION_CONSTANT;
          break;
        case NOS_CHUNK_DATA:
          kind = bound.count(&c) ? NOS_REGION_DATA_BOUND : NOS_REGION_DATA;
          break;
        case NOS_CHUNK_ZERO:
          kind = NOS_REGION_ZERO;
          break;
        default:
          continue;
        }
        uint64_t align = c.raw->align;
        if (align > largestPage(arch)) {
          error(c.describe() + "：揃え " + Twine(align) + " が、アーキテクチャーの一番大きなページを超える");
          continue;
        }
        // 番地の語は 8 byte に揃える（docs/nos.md の 3.3）
        if (kind == NOS_REGION_BOUND || kind == NOS_REGION_DATA_BOUND)
          align = std::max<uint64_t>(align, 8);
        c.piece = newPiece(c.bytes(), align);
        region(kind, arch).body.push_back(c.piece);
      }
  }

  // スレッドごとのデータ：初めの値を持つ塊を先に、0 で始まる塊を後に並べる
  auto build = [&](Template &tpl, uint64_t arch) {
    uint64_t at = 0;
    for (bool zero : {false, true})
      for (Chunk *c : tpl.chunks) {
        if ((c->kind() == NOS_CHUNK_THREAD_ZERO) != zero)
          continue;
        at = alignUp(at, c->raw->align);
        c->threadOffset = at;
        c->piece = &tpl.piece;
        c->pieceOffset = at;
        at += c->bytes();
        tpl.align = std::max(tpl.align, c->raw->align);
        if (!zero)
          tpl.fileBytes = at;
        if (bound.count(c))
          tpl.bound = true;
      }
    tpl.totalBytes = at;
    tpl.piece.bytes = tpl.fileBytes;
    // 区画の揃えは THREAD の align が表す。テンプレートは写す元なので、ファイルの中ではページより大きく揃えない
    tpl.piece.align = std::clamp<uint64_t>(tpl.align, 8, largestPage(arch));
    if (tpl.fileBytes)
      region(tpl.bound ? NOS_REGION_BOUND : NOS_REGION_CONSTANT, arch)
          .body.push_back(&tpl.piece);
  };
  if (threadsCommon) {
    templateStore.emplace_back();
    commonTls = &templateStore.back();
    for (ObjectInput *o : parts.front().p->objects)
      for (Chunk &c : o->chunks)
        if (c.live && !c.kept && c.isThread())
          commonTls->chunks.push_back(&c);
    build(*commonTls, commonArch);
    for (Part &part : parts)
      if (part.hasThreads || threadIndexWord)
        part.tls = commonTls;
  } else {
    for (Part &part : parts) {
      templateStore.emplace_back();
      Template &tpl = templateStore.back();
      for (ObjectInput *o : part.p->objects)
        for (Chunk &c : o->chunks)
          if (c.live && !c.kept && c.isThread())
            tpl.chunks.push_back(&c);
      build(tpl, part.p->index);
      if (part.hasThreads || threadIndexWord)
        part.tls = &tpl;
    }
  }
  // 共通の CONSTANT は頭を持つので、必ずある
  region(NOS_REGION_CONSTANT, commonArch).head.push_back(&headPiece);
}

// ---- 名前と表 ----

void ImageWriter::addStrings() {
  strings.add(ctx.arg.name);
  strings.add("blake3-256");
  for (Part &part : parts) {
    Partition &p = *part.p;
    strings.add(p.architecture);
    names.addRun(part.features);
    for (StringRef lib : part.libraries)
      strings.add(lib);
    for (const ImportItem &i : part.imports) {
      strings.add(i.import->key.Name);
      shapes.add(i.import->key.Shape);
    }
    for (const ExportEntry &e : p.exports) {
      strings.add(e.key.Name);
      shapes.add(e.key.Shape);
    }
    for (const ForwardEntry &f : p.forwards) {
      strings.add(f.key.Name);
      shapes.add(f.key.Shape);
    }
    for (auto &[key, f] : p.paths)
      for (const Choice &c : f.choices) {
        names.addRun(c.features);
        strings.add(c.cpu);
      }
  }
  for (const Attached &a : attached)
    strings.add(a.name);
  stringsFrozen = strings.data().size();
}

/// 表の塊の中身を、表の項にする（docs/nos.md の 5.1）。項の中の番地はイメージの中の位置にする。
void ImageWriter::tableChunks(Part &part, uint64_t kind, uint64_t architecture,
                              bool final) {
  auto it = part.tables.find(kind);
  if (it == part.tables.end())
    return;
  const nos_table_rule *rule = nos_rule_table(kind);
  uint64_t known = rule->entry_bytes;
  struct Entry {
    Chunk *chunk;
    uint64_t index;
    std::vector<uint8_t> bytes;
  };
  std::vector<Entry> entries;
  for (Chunk *c : it->second) {
    if (placed(c) != c)
      continue; // 共通の表は、組の代表の項だけを書く
    uint64_t stride = c->raw->entry_bytes;
    for (uint64_t k = 0; k < c->bytes() / stride; ++k) {
      Entry e{c, k, std::vector<uint8_t>(known, 0)};
      std::memcpy(e.bytes.data(), c->data.data() + k * stride, stride);
      entries.push_back(std::move(e));
    }
    if (final)
      for (const nos_relocation &r : c->relocations) {
        const Target &t = targetOf(*c, r);
        if (!t.isDefined())
          continue;
        Entry &e = entries[entries.size() - c->bytes() / stride + r.offset / stride];
        uint64_t value = positionOf(t.chunk, t.offset) + r.addend;
        write64(e.bytes.data() + r.offset % stride, value);
      }
  }
  // 並びの決まりを持つ表（docs/nos.md の 3.8、3.10）
  if (kind == NOS_TABLE_LANGUAGES || kind == NOS_TABLE_KERNEL)
    llvm::stable_sort(entries, [](const Entry &a, const Entry &b) {
      return read64(a.bytes.data()) < read64(b.bytes.data());
    });
  OutTable &t = table(kind, architecture, known);
  for (Entry &e : entries) {
    if (e.chunk->entryPositions.size() != e.chunk->bytes() / e.chunk->raw->entry_bytes)
      e.chunk->entryPositions.assign(e.chunk->bytes() / e.chunk->raw->entry_bytes, 0);
    e.chunk->entryPositions[e.index] = t.content.size();
    e.chunk->piece = &t.piece;
    t.addBytes(e.bytes);
  }
}

void ImageWriter::buildTables(bool final) {
  for (auto &[key, t] : tableMap)
    t->content.clear();
  uint64_t kind = static_cast<uint64_t>(ctx.arg.kind);
  bool hasEntry = nos_rule_file(kind)->flags & NOS_FILE_RULE_ENTRY;

  OutTable &stringsTable = table(NOS_TABLE_STRINGS, commonArch, 0);
  stringsTable.addBytes(StringRef(strings.data()));
  if (!shapes.data().empty())
    table(NOS_TABLE_SHAPES, commonArch, 0).addBytes(StringRef(shapes.data()));
  if (!names.entries().empty()) {
    OutTable &t = table(NOS_TABLE_NAMES, commonArch, sizeof(nos_name));
    for (const nos_name &n : names.entries())
      t.add(n);
  }

  OutTable &archs = table(NOS_TABLE_ARCHITECTURES, commonArch, sizeof(nos_architecture));
  for (Part &part : parts) {
    nos_architecture a = {};
    Span name = strings.add(part.p->architecture);
    a.name = name.offset;
    a.name_bytes = name.bytes;
    if (hasEntry && part.p->entry.isDefined() && final)
      a.entry = positionOf(part.p->entry.chunk, part.p->entry.offset);
    a.flags = part.p->branchTargets ? NOS_ARCHITECTURE_BRANCH_TARGETS : 0;
    Span run = names.addRun(part.features);
    a.feature_first = run.offset;
    a.feature_count = run.bytes;
    archs.add(a);
  }

  OutTable &regionTable = table(NOS_TABLE_REGIONS, commonArch, sizeof(nos_region));
  uint64_t mapBytes = 0;
  for (Region *r : regions) {
    nos_region e = {};
    e.kind = r->kind;
    e.architecture = r->architecture;
    e.offset = r->offset;
    e.bytes = r->bytes;
    e.align = r->align;
    if (r->kind == NOS_REGION_BOUND || r->kind == NOS_REGION_DATA_BOUND) {
      r->addressMap = mapBytes;
      e.address_map = mapBytes;
      mapBytes += alignUp((r->bytes / 8 + 7) / 8, 8);
    }
    regionTable.add(e);
  }
  if (mapBytes) {
    OutTable &map = table(NOS_TABLE_ADDRESS_MAP, commonArch, 0);
    map.content.assign(mapBytes, 0);
    if (final)
      for (Region *r : regions)
        if (!r->bitmap.empty())
          std::memcpy(map.content.data() + r->addressMap, r->bitmap.data(), r->bitmap.size());
  }

  // インポート（docs/nos.md の 3.4）
  for (Part &part : parts) {
    if (importsCommon && &part != &parts.front())
      break;
    uint64_t arch = importsCommon ? commonArch : part.p->index;
    if (part.libraries.empty())
      continue;
    OutTable &libs = table(NOS_TABLE_LIBRARIES, arch, sizeof(nos_library));
    OutTable &imps = table(NOS_TABLE_IMPORTS, arch, sizeof(nos_import));
    uint64_t next = 0;
    for (StringRef name : part.libraries) {
      nos_library l = {};
      Span s = strings.add(name);
      l.name = s.offset;
      l.name_bytes = s.bytes;
      uint64_t first = next;
      for (const ImportItem &i : part.imports) {
        if (i.import->library != name)
          continue;
        nos_import m = {};
        Span n = strings.add(i.import->key.Name);
        Span sh = shapes.add(i.import->key.Shape);
        m.name = n.offset;
        m.name_bytes = n.bytes;
        m.shape = sh.offset;
        m.shape_bytes = sh.bytes;
        if (final)
          m.word = i.chunk ? positionOf(i.chunk, i.offset) : i.import->word->position;
        m.addend = i.addend;
        m.flags = (i.import->optional ? NOS_IMPORT_OPTIONAL : 0) |
                  (i.relative ? NOS_IMPORT_RELATIVE : 0);
        imps.add(m);
        ++next;
      }
      l.import_first = next > first ? first : 0;
      l.import_count = next - first;
      libs.add(l);
    }
  }

  // エクスポートと転送（docs/nos.md の 3.5）
  const Partition &first = *parts.front().p;
  if (!first.exports.empty()) {
    OutTable &exps = table(NOS_TABLE_EXPORTS, commonArch, sizeof(nos_export));
    for (const ExportEntry &e : first.exports) {
      nos_export x = {};
      Span n = strings.add(e.key.Name);
      Span sh = shapes.add(e.key.Shape);
      x.name = n.offset;
      x.name_bytes = n.bytes;
      x.shape = sh.offset;
      x.shape_bytes = sh.bytes;
      x.flags = e.flags;
      exps.add(x);
    }
    for (Part &part : parts) {
      OutTable &addrs = table(NOS_TABLE_EXPORT_ADDRESSES, part.p->index,
                              sizeof(nos_export_address));
      for (const ExportEntry &e : part.p->exports) {
        nos_export_address a = {};
        if (PathFunction *f = part.p->pathAt(e.definition->chunk, e.definition->offset)) {
          a.flags = NOS_EXPORT_ADDRESS_WORD;
          if (final)
            a.offset = f->word->position;
        } else if (final) {
          a.offset = positionOf(e.definition->chunk, e.definition->offset);
        }
        addrs.add(a);
      }
    }
  }
  if (!first.forwards.empty()) {
    OutTable &fwds = table(NOS_TABLE_FORWARDS, commonArch, sizeof(nos_forward));
    for (const ForwardEntry &f : first.forwards) {
      nos_forward x = {};
      Span n = strings.add(f.key.Name);
      Span sh = shapes.add(f.key.Shape);
      x.name = n.offset;
      x.name_bytes = n.bytes;
      x.shape = sh.offset;
      x.shape_bytes = sh.bytes;
      x.library = std::find(forwardLibraries.begin(), forwardLibraries.end(), f.library) -
                  forwardLibraries.begin();
      fwds.add(x);
    }
  }

  // 関数の任意の道（docs/nos.md の 3.12）
  for (Part &part : parts) {
    std::vector<PathWord> words;
    for (PathFunction *f : part.codePaths)
      words.push_back({f, nullptr, 0});
    words.insert(words.end(), part.pathWords.begin(), part.pathWords.end());
    if (words.empty())
      continue;
    OutTable &choices = table(NOS_TABLE_CHOICES, part.p->index, sizeof(nos_choice));
    std::map<PathFunction *, uint64_t> firstChoice;
    for (const PathWord &w : words) {
      auto [it, inserted] = firstChoice.try_emplace(w.function, choices.content.size() / sizeof(nos_choice));
      if (!inserted)
        continue;
      for (const Choice &c : w.function->choices) {
        nos_choice x = {};
        if (final)
          x.entry = positionOf(c.entry.chunk, c.entry.offset);
        Span run = names.addRun(c.features);
        x.feature_first = run.offset;
        x.feature_count = run.bytes;
        Span cpu = strings.add(c.cpu);
        x.cpu = cpu.offset;
        x.cpu_bytes = cpu.bytes;
        choices.add(x);
      }
    }
    std::vector<nos_path> paths;
    for (const PathWord &w : words) {
      nos_path x = {};
      if (final)
        x.word = w.chunk ? positionOf(w.chunk, w.offset) : w.function->word->position;
      x.choice_first = firstChoice[w.function];
      x.choice_count = w.function->choices.size();
      paths.push_back(x);
    }
    if (final)
      llvm::sort(paths, [](const nos_path &a, const nos_path &b) { return a.word < b.word; });
    OutTable &pt = table(NOS_TABLE_PATHS, part.p->index, sizeof(nos_path));
    for (const nos_path &x : paths)
      pt.add(x);
  }

  // スレッドごとのデータ（docs/nos.md の 3.6）
  for (Part &part : parts) {
    if (!part.tls)
      continue;
    bool shared = part.tls == commonTls;
    if (shared && &part != &parts.front())
      break;
    nos_thread h = {};
    if (final && part.tls->fileBytes)
      h.template_offset = part.tls->piece.position;
    h.file_bytes = part.tls->fileBytes;
    h.total_bytes = part.tls->totalBytes;
    h.align = part.tls->align;
    h.index_offset = threadIndexWord ? (final ? threadIndexWord->position : 0) : NOS_NO_INDEX;
    table(NOS_TABLE_THREAD, shared ? commonArch : part.p->index, sizeof(nos_thread)).add(h);
  }

  // 表の塊から作る表
  for (Part &part : parts)
    for (auto &[kind, chunks] : part.tables) {
      const nos_table_rule *rule = nos_rule_table(kind);
      bool shared = !(rule->flags & NOS_TABLE_RULE_ARCHITECTURE);
      if (shared && &part != &parts.front())
        continue;
      tableChunks(part, kind, shared ? commonArch : part.p->index, final);
    }

  // 巻き戻し（docs/nos.md の 3.8）
  for (Part &part : parts) {
    if (part.unwind.empty())
      continue;
    std::vector<nos_unwind> records;
    std::map<std::vector<uint64_t>, uint64_t> descs;
    std::vector<const std::vector<uint64_t> *> descOrder;
    std::vector<const UnwindRecord *> sorted;
    for (const UnwindRecord &u : part.unwind)
      sorted.push_back(&u);
    if (final)
      llvm::stable_sort(sorted, [](const UnwindRecord *a, const UnwindRecord *b) {
        return positionOf(a->code, a->start) < positionOf(b->code, b->start);
      });
    uint64_t end = 0;
    for (const UnwindRecord *u : sorted) {
      nos_unwind x = {};
      if (final) {
        x.start = positionOf(u->code, u->start);
        if (x.start < end)
          error("アーキテクチャー " + part.p->architecture + " の巻き戻しの記録の範囲が重なる：" +
                u->code->describe());
        end = x.start + u->length;
        if (u->scope)
          x.scope = positionOf(u->scope, u->scopeOffset);
      }
      x.length = u->length;
      auto [it, inserted] = descs.try_emplace(u->frame, descs.size());
      if (inserted)
        descOrder.push_back(&it->first);
      x.frame_desc = it->second;
      records.push_back(x);
    }
    OutTable &ut = table(NOS_TABLE_UNWIND, part.p->index, sizeof(nos_unwind));
    for (const nos_unwind &x : records)
      ut.add(x);
    OutTable &dt = table(NOS_TABLE_UNWIND_DESCS, part.p->index,
                         8 * (1 + part.p->arch->unwindSaved));
    for (const std::vector<uint64_t> *d : descOrder)
      for (uint64_t w : *d)
        dt.add(w);
  }

  // マップしない表（docs/nos.md の 3.9）
  if (!attached.empty()) {
    OutTable &at = table(NOS_TABLE_ATTACHED, commonArch, sizeof(nos_attached));
    for (uint64_t i = 0; i < attached.size(); ++i) {
      nos_attached a = {};
      Span n = strings.add(attached[i].name);
      a.name = n.offset;
      a.name_bytes = n.bytes;
      a.bytes = attached[i].data.size();
      if (final && a.bytes)
        a.offset = attachedPieces[i]->position;
      at.add(a);
    }
  }
  table(NOS_TABLE_DEBUG_ID, commonArch, sizeof(nos_debug_id)).add(nos_debug_id{});
  OutTable &prov = table(NOS_TABLE_PROVENANCE, commonArch, sizeof(nos_provenance));
  nos_provenance pv = {};
  Span hashName = strings.add("blake3-256");
  pv.hash_name = hashName.offset;
  pv.hash_name_bytes = hashName.bytes;
  pv.hash = sizeof(nos_provenance);
  pv.hash_bytes = 32;
  prov.add(pv);
  prov.content.resize(sizeof(nos_provenance) + 32, 0);

  if (strings.data().size() != stringsFrozen)
    error("リンカーの誤り：表を作る途中で STRINGS が増えた");
}

void ImageWriter::placeTables() {
  for (Region *r : regions)
    r->head.erase(std::remove_if(r->head.begin(), r->head.end(),
                                 [&](Piece *p) {
                                   return any_of(tableMap, [&](auto &e) {
                                     return &e.second->piece == p;
                                   });
                                 }),
                  r->head.end());
  unmapped.clear();
  for (auto &[key, t] : tableMap) {
    if (t->content.empty())
      continue;
    t->piece.bytes = t->content.size();
    const nos_table_rule *rule = nos_rule_table(t->kind);
    if (rule->flags & NOS_TABLE_RULE_UNMAPPED) {
      unmapped.push_back(t.get());
      continue;
    }
    region(NOS_REGION_CONSTANT, t->architecture).head.push_back(&t->piece);
  }
  uint64_t count = count_if(tableMap, [](auto &e) { return !e.second->content.empty(); });
  headPiece.bytes = object::nosHeadBytes(count);
  headPiece.align = 8;
}

// ---- 置く ----

void ImageWriter::measure(Region &r) {
  uint64_t at = 0;
  for (std::vector<Piece *> *list : {&r.head, &r.body})
    for (Piece *p : *list) {
      at = alignUp(at, p->align);
      p->position = at;
      at += p->bytes;
    }
  if (r.kind == NOS_REGION_BOUND || r.kind == NOS_REGION_DATA_BOUND)
    at = alignUp(at, 8);
  r.bytes = at;
}

uint64_t ImageWriter::largestPage(uint64_t architecture) {
  uint64_t largest = 0;
  for (const Part &part : parts) {
    if (architecture != commonArch && architecture != part.p->index)
      continue;
    largest = std::max(largest, part.p->arch->pageBytes);
    for (uint64_t l : part.p->arch->largePageBytes)
      largest = std::max(largest, l);
  }
  return largest;
}

uint64_t ImageWriter::regionAlign(const Region &r) {
  uint64_t page = 0;
  std::vector<uint64_t> large;
  // 揃えが一番大きなページを超える物は assignRegions が置かない
  for (const Part &part : parts) {
    if (r.architecture != commonArch && r.architecture != part.p->index)
      continue;
    page = std::max(page, part.p->arch->pageBytes);
    large.insert(large.end(), part.p->arch->largePageBytes.begin(),
                 part.p->arch->largePageBytes.end());
  }
  uint64_t align = page;
  for (std::vector<Piece *> const *list : {&r.head, &r.body})
    for (const Piece *p : *list)
      align = std::max(align, p->align);
  // 大きな領域は、大きなページに揃える（docs/nos.md の 3.2）
  for (uint64_t l : large)
    if (r.bytes >= l)
      align = std::max(align, l);
  return align;
}

void ImageWriter::layout() {
  // 並び：中身を持つ領域は共通、アーキテクチャーの順で、種類の順。ZERO はその後ろ
  auto rank = [](const Region *r) {
    static const uint64_t kinds[] = {NOS_REGION_CODE, NOS_REGION_CONSTANT, NOS_REGION_BOUND,
                                     NOS_REGION_DATA, NOS_REGION_DATA_BOUND, NOS_REGION_ZERO};
    uint64_t k = std::find(std::begin(kinds), std::end(kinds), r->kind) - std::begin(kinds);
    uint64_t arch = r->architecture == commonArch ? 0 : r->architecture + 1;
    bool zero = r->kind == NOS_REGION_ZERO;
    // 共通の CONSTANT は位置 0 に置く（docs/nos.md の 3.2）
    bool first = r->kind == NOS_REGION_CONSTANT && r->architecture == commonArch;
    return std::make_tuple(zero, !first, arch, k);
  };
  regions.clear();
  for (auto &[key, r] : regionMap) {
    measure(*r);
    if (r->bytes)
      regions.push_back(r.get());
  }
  llvm::sort(regions, [&](const Region *a, const Region *b) { return rank(a) < rank(b); });

  uint64_t at = 0;
  bool zeroStarted = false;
  for (Region *r : regions) {
    if (r->kind == NOS_REGION_ZERO && !zeroStarted) {
      zeroStarted = true;
      contentEnd = at;
    }
    r->align = regionAlign(*r);
    at = alignUp(at, r->align);
    r->offset = at;
    at += r->bytes;
  }
  if (!zeroStarted)
    contentEnd = at;

  // 中身を持つ領域の後ろの、次のページから、マップしない表と添付の中身。マップする領域の最後のページに入れない
  uint64_t page = 0;
  for (const Part &part : parts)
    page = std::max(page, part.p->arch->pageBytes);
  uint64_t file = alignUp(contentEnd, page);
  attachedPieces.clear();
  for (const Attached &a : attached) {
    attachedPieces.push_back(newPiece(a.data.size(), 8));
    if (a.data.empty())
      continue;
    file = alignUp(file, 8);
    attachedPieces.back()->position = file;
    file += a.data.size();
  }
  for (OutTable *t : unmapped) {
    file = alignUp(file, 8);
    t->piece.position = file;
    file += t->piece.bytes;
  }
  fileEnd = alignUp(file, 8);
  // ZERO はファイルに中身を持たないので、マップしない物と同じ位置に重なってよい
  for (Region *r : regions)
    for (std::vector<Piece *> *list : {&r->head, &r->body})
      for (Piece *p : *list)
        p->position += r->offset;
  if (fileEnd > NOS_POSITION_MAX || at > NOS_POSITION_MAX)
    error("イメージが大きすぎる（位置と大きさの和は 2^63 未満：docs/nos.md の 3.2）");
}

// ---- 書く ----

void ImageWriter::applyRelocations(Chunk &c, uint64_t at) {
  Partition &p = *c.file->partition;
  for (const nos_relocation &r : c.relocations) {
    const Target &t = targetOf(c, r);
    uint8_t *loc = out.data() + at + r.offset;
    uint64_t P = at + r.offset;
    int64_t A = static_cast<int64_t>(r.addend);
    auto fits32 = [&](int64_t v) {
      if (v != static_cast<int32_t>(v)) {
        error(describeRelocation(c, r) + "：値が 32 bit の幅に届かない（docs/nos.md の 5.4）");
        return false;
      }
      return true;
    };
    auto S = [&] { return static_cast<int64_t>(positionOf(t.chunk, t.offset)); };
    auto T = [&] { return static_cast<int64_t>(placed(t.chunk)->threadOffset + t.offset); };
    switch (r.kind) {
    case NOS_RELOC_ABSOLUTE64:
      // インポートの語と道の語は、読み込みの時にカーネルが書く
      if (t.isImport() || p.pathAt(t.chunk, t.offset))
        write64(loc, 0);
      else
        write64(loc, S() + A);
      break;
    case NOS_RELOC_RELATIVE64:
      write64(loc, t.isImport() ? 0 : S() + A - static_cast<int64_t>(P));
      break;
    case NOS_RELOC_RELATIVE32:
      if (fits32(S() + A - static_cast<int64_t>(P)))
        write32(loc, static_cast<uint32_t>(S() + A - static_cast<int64_t>(P)));
      break;
    case NOS_RELOC_IMAGE64:
      write64(loc, S() + A);
      break;
    case NOS_RELOC_THREAD64:
      write64(loc, T() + A);
      break;
    case NOS_RELOC_THREAD32:
    case NOS_RELOC_THREAD_DIRECT32:
      if (fits32(T() + A))
        write32(loc, static_cast<uint32_t>(T() + A));
      break;
    case NOS_RELOC_WORD_RELATIVE32: {
      int64_t W = t.isImport()
                      ? static_cast<int64_t>(t.import->word->position)
                      : static_cast<int64_t>(p.pathAt(t.chunk, t.offset)->word->position);
      if (fits32(W + A - static_cast<int64_t>(P)))
        write32(loc, static_cast<uint32_t>(W + A - static_cast<int64_t>(P)));
      break;
    }
    case NOS_RELOC_THREAD_INDEX_RELATIVE32: {
      int64_t I = static_cast<int64_t>(threadIndexWord->position);
      if (fits32(I + A - static_cast<int64_t>(P)))
        write32(loc, static_cast<uint32_t>(I + A - static_cast<int64_t>(P)));
      break;
    }
    }
  }
}

void ImageWriter::writeContent() {
  out.assign(fileEnd, 0);
  for (Region *r : regions) {
    if (r->kind == NOS_REGION_CODE) {
      const Arch *arch = parts[r->architecture].p->arch;
      std::memset(out.data() + r->offset, arch->codeFill, r->bytes);
    }
    if (r->kind == NOS_REGION_BOUND || r->kind == NOS_REGION_DATA_BOUND)
      r->bitmap.assign((r->bytes / 8 + 7) / 8, 0);
  }
  for (Part &part : parts)
    for (ObjectInput *o : part.p->objects)
      for (Chunk &c : o->chunks) {
        if (!c.live || c.isTable() || placed(&c) != &c || !c.piece ||
            c.kind() == NOS_CHUNK_THREAD_ZERO || c.kind() == NOS_CHUNK_ZERO)
          continue;
        uint64_t at = c.piece->position + c.pieceOffset;
        if (!c.data.empty())
          std::memcpy(out.data() + at, c.data.data(), c.data.size());
        applyRelocations(c, at);
      }
  // 番地の補正のビットマップ（docs/nos.md の 3.3）
  for (auto &[chunk, offset] : relocated) {
    uint64_t pos = positionOf(chunk, offset);
    for (Region *r : regions)
      if (pos >= r->offset && pos < r->offset + r->bytes && !r->bitmap.empty()) {
        uint64_t word = (pos - r->offset) / 8;
        r->bitmap[word / 8] |= 1u << (word % 8);
      }
  }
  buildTables(true);
  std::vector<const OutTable *> list;
  for (auto &[key, t] : tableMap)
    if (!t->content.empty())
      list.push_back(t.get());
  llvm::sort(list, [](const OutTable *a, const OutTable *b) { return object::nosTableBefore(a, b); });
  // DEBUG_ID と PROVENANCE は、その範囲を 0 にしたファイルから計算するので、writeIdentity が書く
  for (const OutTable *t : list)
    if (t->kind != NOS_TABLE_DEBUG_ID && t->kind != NOS_TABLE_PROVENANCE)
      std::memcpy(out.data() + t->piece.position, t->content.data(), t->content.size());
  for (uint64_t i = 0; i < attached.size(); ++i)
    if (!attached[i].data.empty())
      std::memcpy(out.data() + attachedPieces[i]->position, attached[i].data.data(),
                  attached[i].data.size());
  object::writeNOSHead(out.data(), static_cast<uint64_t>(ctx.arg.kind), strings.add(ctx.arg.name), list);
}

/// DEBUG_ID と PROVENANCE（docs/nos.md の 3.9、10 章）。どちらも、その表の範囲を 0 にしたファイルから計算する。
void ImageWriter::writeIdentity() {
  const OutTable &id = *tableMap.at({NOS_TABLE_DEBUG_ID, commonArch});
  const OutTable &prov = *tableMap.at({NOS_TABLE_PROVENANCE, commonArch});
  debugId = BLAKE3::hash<32>(out);
  std::memcpy(out.data() + id.piece.position, debugId.data(), debugId.size());
  BLAKE3Result<32> hash = BLAKE3::hash<32>(out);
  std::memcpy(out.data() + prov.piece.position, prov.content.data(), sizeof(nos_provenance));
  std::memcpy(out.data() + prov.piece.position + sizeof(nos_provenance), hash.data(), hash.size());
}

void ImageWriter::run() {
  for (const std::unique_ptr<Partition> &p : ctx.partitions)
    parts.emplace_back().p = p.get();
  findCommonChunks();
  for (Part &part : parts) {
    analyze(part);
    collectUnwind(part);
    checkLanguages(part);
  }
  if (errorCount())
    return;
  collectAttached();
  buildLibraries();
  if (errorCount())
    return;
  if (ctx.arg.kind == OutputKind::Kernel)
    for (Part &part : parts)
      if (!part.tables.count(NOS_TABLE_KERNEL))
        error("カーネルは、全部のアーキテクチャーで表 KERNEL を持つ：アーキテクチャー " +
              part.p->architecture + " に無い（docs/nos.md の 3.10）");
  if (ctx.arg.kind == OutputKind::Driver)
    for (uint64_t kind : {NOS_TABLE_DRIVER, NOS_TABLE_DRIVER_RULES})
      if (!parts.front().tables.count(kind))
        error("ドライバーは表 " + getNOSTableKindName(kind) + " を持つ（docs/nos.md の 3.10）");
  if (errorCount())
    return;

  createWords();
  assignRegions();
  for (const Part &part : parts)
    for (const UnwindRecord &u : part.unwind)
      if (u.scope && bound.count(placed(u.scope)))
        error(u.scope->describe() + "：スコープの表が番地の語を持つので、CONSTANT の領域に置けない（docs/nos.md の 3.8）");
  if (errorCount())
    return;
  addStrings();
  // 表の数と大きさは位置に依らないので、位置を 0 にして作って大きさを決め、置いてから作り直す
  layout();
  buildTables(false);
  placeTables();
  layout();
  buildTables(false);
  placeTables();
  layout();
  if (errorCount())
    return;
  writeContent();
  if (errorCount())
    return;
  writeIdentity();
  if (!verifyOutput(out, "イメージ"))
    return;
  writeFile(ctx.arg.out, out);
  if (!ctx.arg.debugOut.empty())
    writeDebugFile(ctx.arg.debugOut, debugId, positionOf);
}

} // namespace

void writeImage() { ImageWriter().run(); }

} // namespace lld::nos
