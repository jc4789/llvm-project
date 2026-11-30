//===- Nocturne/DynamicLibrary.inc - Nocturne DynamicLibrary ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Nocturne のライブラリーは .NLIB イメージで、2 箇所規則（C:\Nocturne\Libraries
// と実行ファイルのフォルダー）で解決して読み込み、エクスポートシンボルを名前で
// 直接引く（プロバイダー・契約・結び付けの表を持たない）。読み込んだイメージは
// プロセスの終わりまで外れない。
//
//===----------------------------------------------------------------------===//

#include "Nocturne.h"
#include <cstring>
#include <memory>
#include <string>

namespace {

struct NocturneLibrary {
  size_t Base;
};

/// SymbolsMutex の下で使う。
std::vector<std::unique_ptr<NocturneLibrary>> &nocturneLibraries() {
  static std::vector<std::unique_ptr<NocturneLibrary>> Libraries;
  return Libraries;
}

void *nocturneLibraryHandle(size_t Base) {
  auto &G = getGlobals();
  SmartScopedLock<true> Lock(G.SymbolsMutex);
  for (auto &L : nocturneLibraries())
    if (L->Base == Base)
      return L.get();
  nocturneLibraries().push_back(std::make_unique<NocturneLibrary>(
      NocturneLibrary{Base}));
  return nocturneLibraries().back().get();
}

std::string nocturneLoadFailure(const char *File, n_result R) {
  std::string Text = std::string(File) + "：";
  struct n_link_failure F = {};
  F.bytes = sizeof F;
  if (n_image_failure(&F) < 0)
    return Text + sys::nocturne::resultText(R);
  return Text + sys::nocturne::outText([&F](char *Why, size_t Capacity) {
           return n_locale_link_failure(&F, Why, Capacity);
         });
}

void *nocturneLoad(const char *File, std::string *Err) {
  n_document Document;
  n_result R = n_document_open(File, std::strlen(File), N_DOCUMENT_ACCESS_READ,
                               &Document);
  if (R < 0) {
    if (Err)
      *Err = std::string(File) + "：" + sys::nocturne::resultText(R);
    return nullptr;
  }
  struct n_image Image = {};
  Image.bytes = sizeof Image;
  R = n_image_load(Document, &Image);
  n_handle_close(n_handle{Document.handle});
  if (R < 0) {
    if (Err)
      *Err = nocturneLoadFailure(File, R);
    return nullptr;
  }
  return nocturneLibraryHandle(Image.base);
}

// compiler-rt の builtins：各イメージへ静的にリンクされるため .NLIB のエクスポート
// には出ない。JIT コードから呼ばれる補助関数の実体を返す。
#define NOCTURNE_RUNTIME_SYMBOLS(X)                                            \
  X(__divti3) X(__modti3) X(__udivti3) X(__umodti3) X(__divmodti4)             \
  X(__udivmodti4) X(__multi3) X(__muloti4) X(__mulodi4) X(__mulosi4)           \
  X(__ashlti3) X(__ashrti3) X(__lshrti3) X(__negti2) X(__popcountti2)          \
  X(__clzti2) X(__ctzti2) X(__ffsti2) X(__parityti2) X(__cmpti2) X(__ucmpti2)  \
  X(__fixsfti) X(__fixdfti) X(__fixxfti) X(__fixunssfti) X(__fixunsdfti)       \
  X(__fixunsxfti) X(__floattisf) X(__floattidf) X(__floattixf)                 \
  X(__floatuntisf) X(__floatuntidf) X(__floatuntixf) X(__fixxfdi)              \
  X(__fixunsxfdi) X(__fixunsxfsi) X(__floatdixf) X(__floatundixf)              \
  X(__extendhfsf2) X(__extendhfdf2) X(__extendhfxf2) X(__truncsfhf2)           \
  X(__truncdfhf2) X(__truncxfhf2) X(__truncsfbf2) X(__truncdfbf2)              \
  X(__extendbfsf2) X(__gnu_f2h_ieee) X(__gnu_h2f_ieee) X(__powisf2)            \
  X(__powidf2) X(__powixf2) X(__mulsc3) X(__muldc3) X(__mulxc3) X(__divsc3)    \
  X(__divdc3) X(__divxc3)

#define NOCTURNE_DECLARE_RUNTIME(Name)                                         \
  extern "C" void nocturne_runtime_##Name() asm(#Name);
NOCTURNE_RUNTIME_SYMBOLS(NOCTURNE_DECLARE_RUNTIME)
#undef NOCTURNE_DECLARE_RUNTIME

struct NocturneRuntimeSymbol {
  const char *Name;
  void (*Address)();
};
#define NOCTURNE_RUNTIME_ENTRY(Name) {#Name, &nocturne_runtime_##Name},
const NocturneRuntimeSymbol NocturneRuntimeSymbols[] = {
    NOCTURNE_RUNTIME_SYMBOLS(NOCTURNE_RUNTIME_ENTRY)};
#undef NOCTURNE_RUNTIME_ENTRY
#undef NOCTURNE_RUNTIME_SYMBOLS

} // namespace

DynamicLibrary::HandleSet::~HandleSet() {
  DynamicLibrary::SearchOrder = DynamicLibrary::SO_Linker;
}

void *DynamicLibrary::HandleSet::DLOpen(const char *File, std::string *Err) {
  if (!File)
    return &getGlobals().OpenedHandles;
  void *Handle = nocturneLoad(File, Err);
  return Handle ? Handle : &Invalid;
}

void DynamicLibrary::HandleSet::DLClose(void *Handle) {}

static void *DoSearch(const char *SymbolName) {
  for (const NocturneRuntimeSymbol &S : NocturneRuntimeSymbols)
    if (!strcmp(S.Name, SymbolName))
      return reinterpret_cast<void *>(S.Address);
  return nullptr;
}

void *DynamicLibrary::HandleSet::DLSym(void *Handle, const char *Symbol) {
  Globals &G = getGlobals();
  if (Handle == &G.OpenedHandles) {
    SmartScopedLock<true> Lock(G.SymbolsMutex);
    auto I = G.ExplicitSymbols.find(Symbol);
    if (I != G.ExplicitSymbols.end())
      return I->second;
    if (void *Ptr = G.OpenedHandles.LibLookup(Symbol, SearchOrder))
      return Ptr;
    return DoSearch(Symbol);
  }
  auto *L = static_cast<NocturneLibrary *>(Handle);
  n_result Address = n_image_symbol(L->Base, Symbol, std::strlen(Symbol));
  return Address < 0 ? nullptr : reinterpret_cast<void *>(Address);
}
