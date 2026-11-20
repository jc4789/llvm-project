//===- Symbols.cpp --------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Symbols.h"
#include "InputFiles.h"
#include "lld/Common/ErrorHandler.h"
#include "lld/Common/Memory.h"
#include <algorithm>

using namespace llvm;

namespace lld::nos {

std::string Symbol::describe() const {
  if (!local)
    return name.str();
  StringRef shown = name;
  if (shown.empty() && section)
    shown = section->name;
  return (shown + "（" + file->name + "）").str();
}

Symbol *SymbolTable::find(StringRef name) const {
  return map.lookup(CachedHashStringRef(name));
}

Symbol *SymbolTable::insert(StringRef name) {
  auto [it, inserted] = map.try_emplace(CachedHashStringRef(name), nullptr);
  if (inserted) {
    it->second = make<Symbol>();
    it->second->name = name;
    order.push_back(it->second);
  }
  return it->second;
}

// 定義と参照の visibility の中で一番狭いもの（IMAGE が EXPORTABLE より狭い）。
static void narrow(Symbol *s, uint8_t visibility) {
  s->visibility = std::min(s->visibility, visibility);
}

void SymbolTable::reference(Symbol *s, bool weak, uint8_t type,
                            uint8_t visibility) {
  narrow(s, visibility);
  s->referenced = true;
  if (!s->isDefinedHere() && s->type == NOS_SYMBOL_NONE)
    s->type = type;
  if (weak)
    return;
  s->strongReference = true;
  if (s->kind == Symbol::Kind::Lazy)
    fetch(s);
}

void SymbolTable::define(Symbol *s, ObjectFile *file, Section *section,
                         uint64_t value, uint64_t size, uint8_t binding,
                         uint8_t type, uint8_t visibility) {
  narrow(s, visibility);
  switch (s->kind) {
  case Symbol::Kind::Defined:
  case Symbol::Kind::Absolute:
    if (s->binding == NOS_BINDING_GLOBAL && binding == NOS_BINDING_GLOBAL) {
      error("シンボル " + s->name + " の定義が二つある\n>>> " + s->file->name +
            "\n>>> " + file->name);
      return;
    }
    if (s->binding == NOS_BINDING_GLOBAL || binding == NOS_BINDING_WEAK)
      return; // 先の定義が残る
    break;
  case Symbol::Kind::ArrayFirst:
  case Symbol::Kind::ArrayEnd:
  case Symbol::Kind::TlsBase:
    llvm_unreachable("リンカーの定義はファイルを全部読んだ後に作る");
  case Symbol::Kind::Undefined:
  case Symbol::Kind::Lazy:
    break;
  }
  s->kind = section ? Symbol::Kind::Defined : Symbol::Kind::Absolute;
  s->binding = binding;
  s->type = type;
  s->file = file;
  s->section = section;
  s->value = value;
  s->size = size;
  s->archive = nullptr;
}

void SymbolTable::defineLazy(Symbol *s, ObjectFile *file, ArchiveFile *archive,
                             uint32_t member) {
  if (s->kind != Symbol::Kind::Undefined)
    return; // 先の定義か遅延の定義が残る
  s->kind = Symbol::Kind::Lazy;
  s->file = file;
  s->archive = archive;
  s->member = member;
  if (s->strongReference)
    fetch(s);
}

void SymbolTable::defineLinker(Symbol *s, Symbol::Kind kind,
                               NamedArray *array) {
  if (s->isDefinedHere()) {
    error("シンボル " + s->name + " はリンカーが定義するが、" + s->file->name +
          " も定義している");
    return;
  }
  s->kind = kind;
  s->binding = NOS_BINDING_GLOBAL;
  s->file = nullptr;
  s->archive = nullptr;
  s->array = array;
}

// 遅延の定義のファイルを読むことにする。シンボルは、そのファイルが定義する
// までは未定義に戻る（ほかの遅延の定義が後から入れる）。
void SymbolTable::fetch(Symbol *s) {
  if (s->archive) {
    if (ObjectFile *f = s->archive->extract(s->member))
      pending.push_back(f);
  } else if (!s->file->fetched) {
    s->file->fetched = true;
    pending.push_back(s->file);
  }
  s->kind = Symbol::Kind::Undefined;
  s->file = nullptr;
  s->archive = nullptr;
}

} // namespace lld::nos
