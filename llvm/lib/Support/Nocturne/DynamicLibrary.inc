//===- Nocturne/DynamicLibrary.inc - Nocturne DynamicLibrary ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Nocturne のライブラリーは .NLIB イメージで、n_library_load で読み込み、
// エクスポートシンボルを n_image_symbol で引く。読み込んだイメージはプロセスの
// 終わりまで外れない。
//
//===----------------------------------------------------------------------===//

#include "Nocturne.h"
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace {

struct NocturneLibrary {
  const struct n_image *Image;
};

/// SymbolsMutex の下で使う。
std::vector<std::unique_ptr<NocturneLibrary>> &nocturneLibraries() {
  static std::vector<std::unique_ptr<NocturneLibrary>> Libraries;
  return Libraries;
}

void *nocturneLibraryHandle(const struct n_image *Image) {
  auto &G = getGlobals();
  SmartScopedLock<true> Lock(G.SymbolsMutex);
  for (auto &L : nocturneLibraries())
    if (L->Image == Image)
      return L.get();
  nocturneLibraries().push_back(
      std::make_unique<NocturneLibrary>(NocturneLibrary{Image}));
  return nocturneLibraries().back().get();
}

std::string formatLinkFailure(const char *File, n_result R,
                              const struct n_frame *FailureFrame,
                              uint64_t FailureBytes) {
  std::string Text = std::string(File) + "：";
  if (FailureFrame && n_frame_fits(FailureFrame, FailureBytes) &&
      n_frame_is(FailureFrame, N_LINK_FAILURE_SCHEMA) &&
      FailureFrame->payload_bytes >= sizeof(struct n_link_failure)) {
    const auto *F = static_cast<const struct n_link_failure *>(
        n_frame_payload(FailureFrame));
    Text += "リンク失敗(理由=" + std::to_string(F->reason) + ")";
    if (n_frame_slice_fits(FailureFrame, F->library, 1) && F->library.count) {
      n_text T = n_frame_text(FailureFrame, F->library);
      Text += " library=";
      Text.append(reinterpret_cast<const char *>(T.utf8_ptr), T.byte_len);
    }
    if (n_frame_slice_fits(FailureFrame, F->symbol, 1) && F->symbol.count) {
      n_text T = n_frame_text(FailureFrame, F->symbol);
      Text += " symbol=";
      Text.append(reinterpret_cast<const char *>(T.utf8_ptr), T.byte_len);
    }
    return Text;
  }
  return Text + sys::nocturne::resultText(R);
}

void *nocturneLoad(const char *File, std::string *Err) {
  sys::nocturne::OwnedHandle FileHandle;
  n_result R = sys::nocturne::openStorePath(
      File, N_STORE_ACCESS_READ | N_STORE_ACCESS_LOAD, FileHandle);
  if (R < 0) {
    if (Err)
      *Err = std::string(File) + "：" + sys::nocturne::resultText(R);
    return nullptr;
  }
  alignas(8) uint8_t FailureBuf[1024] = {};
  auto *FailureFrame = reinterpret_cast<struct n_frame *>(FailureBuf);
  const struct n_image *Image = nullptr;
  R = n_library_load(0, FileHandle.H, FailureFrame, sizeof(FailureBuf), &Image);
  if (R < 0 || !Image) {
    if (Err)
      *Err = formatLinkFailure(File, R, FailureFrame, sizeof(FailureBuf));
    return nullptr;
  }
  return nocturneLibraryHandle(Image);
}

// OS 基盤ライブラリー（core.NLIB / c.NLIB / cxx.NLIB）の読み込み済みイメージから
// JIT 実行時にランタイムシンボル（compiler-rt builtins や C/C++ 関数）を引く。
const std::vector<const struct n_image *> &systemRuntimeImages() {
  static std::once_flag Once;
  static std::vector<const struct n_image *> Images;
  std::call_once(Once, [] {
    const struct n_startup_frame *Sf = n_process_startup();
    if (!Sf || !Sf->system)
      return;
    static const char *const LibNames[] = {
        "Libraries\\core.NLIB",
        "Libraries\\c.NLIB",
        "Libraries\\cxx.NLIB",
    };
    for (const char *Rel : LibNames) {
      n_handle Fh = 0;
      if (n_handle_open(Sf->system, sys::nocturne::textOf(Rel),
                        N_STORE_ACCESS_READ | N_STORE_ACCESS_LOAD, nullptr,
                        &Fh) < 0)
        continue;
      const struct n_image *Img = nullptr;
      if (n_library_load(0, Fh, nullptr, 0, &Img) >= 0 && Img)
        Images.push_back(Img);
      n_handle_close(Fh);
    }
  });
  return Images;
}

void *DoSearch(const char *SymbolName) {
  if (!SymbolName || !*SymbolName)
    return nullptr;
  n_text Name = sys::nocturne::textOf(SymbolName);
  for (const struct n_image *Img : systemRuntimeImages()) {
    void *Addr = nullptr;
    if (n_image_symbol(Img, Name, nullptr, 0, &Addr) >= 0 && Addr)
      return Addr;
  }
  return nullptr;
}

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

void DynamicLibrary::HandleSet::DLClose(void *Handle) { (void)Handle; }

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
  void *Addr = nullptr;
  n_result R =
      n_image_symbol(L->Image, sys::nocturne::textOf(Symbol), nullptr, 0, &Addr);
  return R < 0 ? nullptr : Addr;
}
