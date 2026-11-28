//===- Nocturne/Signals.inc - Nocturne Signals Implementation --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Nocturne にシグナルは無い。fault を起こしたアプリは終わり、系がその場所を報告する。止められたアプリ（端末の
// Ctrl+C）はただ終わる。どちらもアプリのコードを走らせないが、出力を半分だけ残すこともない：アプリが置き換える
// 文書（fs::CD_CreateAlways）は、新しい中身が全部保存されるまで古い中身を保つ。LLVM が諦める時に消すもの
// （report_fatal_error が呼ぶ RunInterruptHandlers）は、ここで消す。
//
//===----------------------------------------------------------------------===//

#include "Nocturne.h"
#include "llvm/Support/ExitCodes.h"
#include "llvm/Support/StringSaver.h"
#include <atomic>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

using namespace llvm;

static StringRef Argv0;

static std::atomic<void (*)()> OneShotPipeSignalFunction = nullptr;

namespace {
// RemoveFileOnSignal が名指した文書の完全なパス：消す前にアプリの今のフォルダーが変わりうる。
struct FilesToRemove {
  std::mutex Lock;
  std::vector<std::string> Paths;
};
} // namespace

// 壊さない：アプリが終わる途中で report_fatal_error が走りうる。
static FilesToRemove &filesToRemove() {
  static FilesToRemove *Files = new FilesToRemove();
  return *Files;
}

static void removeFilesToRemove() {
  FilesToRemove &Files = filesToRemove();
  std::lock_guard<std::mutex> Guard(Files.Lock);
  for (const std::string &Path : Files.Paths) {
    // 文書だけ：その後にその名前を取ったフォルダーは消さない。
    struct n_entry Entry = {};
    Entry.bytes = sizeof Entry;
    if (n_entry_info(Path.data(), Path.size(), &Entry) >= 0 &&
        Entry.kind == N_KIND_DOCUMENT)
      n_entry_remove(Path.data(), Path.size());
  }
}

static std::string completeName(StringRef Filename) {
  SmallString<256> Path;
  if (sys::nocturne::completePath(Filename, Path))
    return Filename.str();
  return std::string(Path);
}

void sys::unregisterHandlers() {}

void sys::CleanupOnSignal(uintptr_t Context) {
  removeFilesToRemove();
  llvm::sys::RunSignalHandlers();
}

void sys::RunInterruptHandlers() { removeFilesToRemove(); }

// アプリが答える割り込みも情報の求めも無い。
void llvm::sys::SetInterruptFunction(void (*IF)()) {}

void llvm::sys::SetInfoSignalFunction(void (*Handler)()) {}

void llvm::sys::SetOneShotPipeSignalFunction(void (*Handler)()) {
  OneShotPipeSignalFunction.exchange(Handler);
}

void llvm::sys::DefaultOneShotPipeSignalHandler() { exit(EX_IOERR); }

// 書き込みが、チャネルをもう誰も読まないと知った。
void llvm::sys::CallOneShotPipeSignalHandler() {
  if (auto Handler = OneShotPipeSignalFunction.exchange(nullptr))
    Handler();
}

bool llvm::sys::RemoveFileOnSignal(StringRef Filename, std::string *ErrMsg) {
  std::string Path = completeName(Filename);
  FilesToRemove &Files = filesToRemove();
  std::lock_guard<std::mutex> Guard(Files.Lock);
  Files.Paths.push_back(std::move(Path));
  return false;
}

void llvm::sys::DontRemoveFileOnSignal(StringRef Filename) {
  std::string Path = completeName(Filename);
  FilesToRemove &Files = filesToRemove();
  std::lock_guard<std::mutex> Guard(Files.Lock);
  llvm::erase(Files.Paths, Path);
}

void llvm::sys::AddSignalHandler(sys::SignalHandlerCallback FnPtr, void *Cookie,
                                 bool NeedsPOSIXUtilitySignalHandling) {
  insertSignalHandler(FnPtr, Cookie);
}

// 番地を含むイメージ（n_image_for_address）とその中の差。プログラムのイメージのほかは、どの文書のイメージか
// を系が言わないので、名前の分からない番地は報告の外にする。
static bool findModulesAndOffsets(void **StackTrace, int Depth,
                                  const char **Modules, intptr_t *Offsets,
                                  const char *MainExecutableName,
                                  StringSaver &StrPool) {
  if (!MainExecutableName || !*MainExecutableName)
    return false;
  const char *Module = StrPool.save(MainExecutableName).data();
  for (int I = 0; I < Depth; ++I) {
    Modules[I] = nullptr;
    Offsets[I] = 0;
    struct n_image Image = {};
    Image.bytes = sizeof Image;
    size_t Address = reinterpret_cast<size_t>(StackTrace[I]);
    if (n_image_for_address(Address, &Image) < 0 ||
        !(Image.flags & N_IMAGE_FLAGS_PROGRAM))
      continue;
    Modules[I] = Module;
    Offsets[I] = static_cast<intptr_t>(Address - Image.base);
  }
  return true;
}

static bool printMarkupContext(raw_ostream &OS,
                               const char *MainExecutableName) {
  return false;
}

// 系はまだアプリにスタックの枠を渡さない。
void llvm::sys::PrintStackTrace(raw_ostream &OS, int Depth) {}

static void PrintStackTraceSignalHandler(void *) {
  sys::PrintStackTrace(llvm::errs());
}

void llvm::sys::DisableSystemDialogsOnCrash() {}

void llvm::sys::PrintStackTraceOnErrorSignal(StringRef Argv0,
                                             bool DisableCrashReporting) {
  ::Argv0 = Argv0;
  AddSignalHandler(PrintStackTraceSignalHandler, nullptr);
}
