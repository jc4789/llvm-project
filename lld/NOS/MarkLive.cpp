//===- MarkLive.cpp -------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MarkLive.h"
#include "InputFiles.h"
#include "Symbols.h"

namespace lld::nos {

namespace {
class Marker {
public:
  explicit Marker(Ctx &ctx) : ctx(ctx) {}
  void run();

private:
  void mark(Section *sec);
  void markSymbol(const Symbol *s);
  void markReloc(const Reloc &r);
  void process(Section *sec);

  Ctx &ctx;
  std::vector<Section *> worklist;
};
} // namespace

// DEBUG、BLOB、STACK_SIZES は最後に（親が残る時だけ）決める。巻き戻しの
// 記録（UNWIND）と言語の表は関数のセクションの子なので、関数が残る時に
// 残り、記録のリロケーションは関数を残さない。
static bool markable(const Section &sec) {
  switch (sec.role) {
  case NOS_ROLE_DEBUG:
  case NOS_ROLE_BLOB:
  case NOS_ROLE_STACK_SIZES:
    return false;
  }
  return true;
}

void Marker::mark(Section *sec) {
  if (sec->live || sec->discarded || !markable(*sec))
    return;
  // 子が残れば親も残る：親に印を付ければ、親が子に付ける。
  if (sec->parent && !sec->parent->live) {
    mark(sec->parent);
    return;
  }
  sec->live = true;
  worklist.push_back(sec);
}

void Marker::markSymbol(const Symbol *s) {
  switch (s->kind) {
  case Symbol::Kind::Defined:
    mark(s->section);
    return;
  case Symbol::Kind::ArrayFirst:
  case Symbol::Kind::ArrayEnd:
    for (Section *sec : s->array->sections)
      mark(sec);
    return;
  case Symbol::Kind::Undefined:
  case Symbol::Kind::Lazy:
  case Symbol::Kind::Absolute:
  case Symbol::Kind::TlsBase:
  case Symbol::Kind::ImageBase:
    return;
  }
}

void Marker::markReloc(const Reloc &r) {
  markSymbol(r.sym);
  // ライブラリーのディスクリプターは解決の関数を指す。
  if (r.kind == NOS_X86_64_TLS_DESCRIPTOR32 && ctx.tlsResolver &&
      ctx.arg.kind == OutputKind::Library)
    markSymbol(ctx.tlsResolver);
}

void Marker::process(Section *sec) {
  for (Section *child : sec->children)
    mark(child);
  for (const Reloc &r : sec->relocs)
    markReloc(r);
}

void Marker::run() {
  auto root = [&](llvm::StringRef name) {
    if (Symbol *s = ctx.symtab->find(name))
      markSymbol(s);
  };
  if (!ctx.arg.entry.empty())
    root(ctx.arg.entry);
  for (llvm::StringRef name : ctx.arg.undefined)
    root(name);
  // エクスポートは定義のシンボルを根にする。転送の行は自分の定義を持たない。
  for (const ExportRow &e : ctx.arg.exports)
    if (!e.isForward())
      root(e.definition);
  // プログラムが置き換える名前は、プログラムの中に参照が無くても、プロセスの
  // ほかのイメージが呼ぶ。
  for (const Replacement &r : ctx.replacements)
    markSymbol(r.definition);
  for (ObjectFile *f : ctx.objects) {
    for (Section *sec : f->sections) {
      bool root = (sec->flags & NOS_SECTION_RETAIN) ||
                  sec->role == NOS_ROLE_DECLARATION ||
                  sec->role == NOS_ROLE_INIT || sec->role == NOS_ROLE_FINI;
      if (root)
        mark(sec);
    }
  }
  while (!worklist.empty()) {
    Section *sec = worklist.back();
    worklist.pop_back();
    process(sec);
  }
  for (ObjectFile *f : ctx.objects)
    for (Section *sec : f->sections)
      if (sec->role == NOS_ROLE_DEBUG || sec->role == NOS_ROLE_BLOB ||
          sec->role == NOS_ROLE_STACK_SIZES)
        sec->live = !sec->discarded && (!sec->parent || sec->parent->live);
}

void markLive(Ctx &ctx) { Marker(ctx).run(); }

void markAllLive(Ctx &ctx) {
  for (ObjectFile *f : ctx.objects)
    for (Section *sec : f->sections)
      sec->live = !sec->discarded;
}

} // namespace lld::nos
