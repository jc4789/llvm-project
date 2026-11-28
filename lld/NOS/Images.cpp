//===- Images.cpp ---------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Images.h"
#include "Symbols.h"
#include "lld/Common/ErrorHandler.h"
#include "lld/Common/Memory.h"
#include "llvm/ADT/CachedHashString.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"

using namespace llvm;

namespace lld::nos {

const ImageFile *findProvider(const Ctx &ctx, StringRef name, uint32_t major,
                              uint32_t &index) {
  for (const ImageFile *f : ctx.images) {
    int i = f->provideIndex(name, major);
    if (i >= 0) {
      index = i;
      return f;
    }
  }
  return nullptr;
}

std::optional<ImageEntry> findEntry(const Ctx &ctx, StringRef provider,
                                    uint32_t major, StringRef name) {
  uint32_t p;
  const ImageFile *f = findProvider(ctx, provider, major, p);
  if (!f)
    return std::nullopt;
  for (uint32_t i = 0; i < f->exports.size(); i++)
    if (f->exports[i].provider == p && f->exports[i].name == name)
      return ImageEntry{f, i};
  return std::nullopt;
}

namespace {
class Resolver {
public:
  explicit Resolver(Ctx &ctx) : ctx(ctx) {}
  void run();

private:
  std::optional<ImageEntry> lookup(const ImageFile *f, uint32_t provider,
                                   StringRef name) const;
  std::optional<ImageEntry> endpoint(ImageEntry e) const;
  std::string describe(ImageEntry e) const;
  void defined(Symbol *s);
  void undefined(Symbol *s);

  Ctx &ctx;
  // 名前から、それを持つ入力のイメージの項（コマンドラインの順）。
  DenseMap<CachedHashStringRef, SmallVector<ImageEntry, 1>> offered;
  // 自分の --exports の置き換えられる名前。
  DenseMap<CachedHashStringRef, const ExportRow *> ownReplaceable;
  uint64_t entryCount = 0;
};
} // namespace

std::optional<ImageEntry> Resolver::lookup(const ImageFile *f,
                                           uint32_t provider,
                                           StringRef name) const {
  auto it = offered.find(CachedHashStringRef(name));
  if (it == offered.end())
    return std::nullopt;
  for (const ImageEntry &e : it->second)
    if (e.image == f && e.get().provider == provider)
      return e;
  return std::nullopt;
}

// 転送をたどった最後の項（エクスポート）。行き先のプロバイダーか名前が入力の
// イメージに無ければ std::nullopt。鎖の段の数は項の数を超えないので、輪のある
// 細工したイメージでも止まる。
std::optional<ImageEntry> Resolver::endpoint(ImageEntry e) const {
  for (uint64_t step = 0; step <= entryCount; step++) {
    const ImageFile::Export &x = e.get();
    if (!x.forward)
      return e;
    const ImageFile::Provider &t = e.image->required[x.target];
    uint32_t p;
    const ImageFile *f = findProvider(ctx, t.name, t.major, p);
    if (!f)
      return std::nullopt;
    std::optional<ImageEntry> next = lookup(f, p, x.name);
    if (!next)
      return std::nullopt;
    e = *next;
  }
  return std::nullopt;
}

std::string Resolver::describe(ImageEntry e) const {
  const ImageFile::Export &x = e.get();
  const ImageFile::Provider &p = e.image->provides[x.provider];
  return (e.image->name + " の " + p.name + " " + Twine(p.major) + "." +
          Twine(p.minor) + (x.forward ? "（転送の項）" : ""))
      .str();
}

// オブジェクトかアーカイブが定義した名前。
void Resolver::defined(Symbol *s) {
  CachedHashStringRef key(s->name);
  if (ownReplaceable.count(key)) {
    error("置き換えられるエクスポート " + s->name +
          " を、提供する側のオブジェクトが定義している（標準の実装は "
          "definition= の内部の名前で定義する）\n>>> " +
          s->file->name);
    return;
  }
  auto it = offered.find(key);
  if (it == offered.end())
    return;
  // 旗は、転送をたどった行き先のエクスポートのもの。
  std::optional<ImageEntry> replaceable, exclusive;
  for (const ImageEntry &e : it->second) {
    std::optional<ImageEntry> end = endpoint(e);
    if (!end)
      continue;
    uint32_t flags = end->get().flags;
    if ((flags & NOS_EXPORT_REPLACEABLE) && !replaceable)
      replaceable = e;
    if ((flags & NOS_EXPORT_EXCLUSIVE) && !exclusive)
      exclusive = e;
  }
  if (replaceable) {
    if (ctx.arg.kind != OutputKind::Program)
      error(s->name + " は " + describe(*replaceable) +
            " の置き換えられるエクスポートで、プログラムだけが定義できる（"
            "確保と解放の仕組みが混ざる）\n>>> " +
            s->file->name);
    else if (s->kind != Symbol::Kind::Defined)
      error(s->name + " は " + describe(*replaceable) +
            " の置き換えられるエクスポートで、絶対シンボルにできない\n>>> " +
            s->file->name);
    else
      ctx.replacements.push_back({s, replaceable->image,
                                  replaceable->get().provider,
                                  replaceable->get().since});
    return;
  }
  if (exclusive)
    error(s->name + " は " + describe(*exclusive) +
          " がエクスポートし、同じ名前の定義をほかのイメージに置けない（"
          "NOS_EXPORT_EXCLUSIVE。プロセスの状態が二つに分かれる）\n>>> " +
          s->file->name);
}

// 参照があって、オブジェクトとアーカイブに定義の無い名前。
void Resolver::undefined(Symbol *s) {
  CachedHashStringRef key(s->name);
  if (auto own = ownReplaceable.find(key); own != ownReplaceable.end()) {
    s->import = make<ImportTarget>(
        ImportTarget{nullptr, 0, own->second->provider, own->second->since});
    return;
  }
  auto it = offered.find(key);
  if (it == offered.end())
    return;
  ArrayRef<ImageEntry> entries = it->second;
  // 契約の宣言への参照（オブジェクトの CONTRACT_SYMBOLS）は、書かれた
  // プロバイダーの major のエクスポートからだけ解決する。
  SmallVector<ImageEntry, 1> contractEntries;
  if (s->contract) {
    for (const ImageEntry &e : entries) {
      const ImageFile::Provider &p = e.image->provides[e.get().provider];
      if (p.name == s->contract->provider && p.major == s->contract->major)
        contractEntries.push_back(e);
    }
    if (contractEntries.empty()) {
      error("契約 " + s->contract->provider + " " +
            Twine(s->contract->major) + " の " + s->name +
            " を、その契約を提供する入力のイメージが持たない（" +
            describe(entries.front()) + " が同じ名前を持つ）\n>>> " +
            s->contract->file->name);
      return;
    }
    entries = contractEntries;
  }
  // 転送の項とその行き先は一つに数え、エクスポートそのものを選ぶ。
  ImageEntry chosen = entries.front();
  std::optional<ImageEntry> chosenEnd = endpoint(chosen);
  for (const ImageEntry &e : entries.drop_front()) {
    std::optional<ImageEntry> end = endpoint(e);
    if (end && chosenEnd && end->image == chosenEnd->image &&
        end->index == chosenEnd->index) {
      if (chosen.get().forward && !e.get().forward)
        chosen = e;
      continue;
    }
    error("名前 " + s->name + " を、二つの入力が提供する\n>>> " +
          describe(chosen) + "\n>>> " + describe(e));
    return;
  }
  const ImageFile::Export &x = chosen.get();
  if (s->contract && x.since != s->contract->since) {
    error(s->name + "：ヘッダーの契約では " + s->contract->provider + " " +
          Twine(s->contract->major) + "." + Twine(s->contract->since) +
          " で現れ、" + describe(chosen) + " のエクスポートでは ." +
          Twine(x.since) + "（SDK とライブラリーが食い違う）\n>>> " +
          s->contract->file->name);
    return;
  }
  s->import = make<ImportTarget>(ImportTarget{chosen.image, x.provider, {},
                                              x.since});
}

void Resolver::run() {
  if (ctx.arg.kind == OutputKind::Library)
    for (const ExportRow &e : ctx.arg.exports)
      if (!e.isForward() && (e.flags & NOS_EXPORT_REPLACEABLE))
        ownReplaceable.try_emplace(CachedHashStringRef(e.name), &e);
  for (const ImageFile *f : ctx.images) {
    for (uint32_t i = 0; i < f->exports.size(); i++)
      offered[CachedHashStringRef(f->exports[i].name)].push_back({f, i});
    entryCount += f->exports.size();
  }
  if (offered.empty() && ownReplaceable.empty())
    return;
  for (Symbol *s : ctx.symtab->symbols()) {
    switch (s->kind) {
    case Symbol::Kind::Defined:
    case Symbol::Kind::Absolute:
      defined(s);
      break;
    case Symbol::Kind::Undefined:
    case Symbol::Kind::Lazy:
      if (s->referenced)
        undefined(s);
      break;
    case Symbol::Kind::ArrayFirst:
    case Symbol::Kind::ArrayEnd:
    case Symbol::Kind::TlsBase:
    case Symbol::Kind::ImageBase:
      break;
    }
  }
}

void resolveImages(Ctx &ctx) { Resolver(ctx).run(); }

} // namespace lld::nos
