//===- Nocturne/Signals.inc - Nocturne Signals Implementation --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Nocturne にシグナルは無い。fault を起こしたプロセスはカーネルが終了し場所を報告する。
// LLVM が諦める時に消す一時ファイル（RunInterruptHandlers）をここで処理する。
//
//===----------------------------------------------------------------------===//

#include "Nocturne.h"
#include "llvm/Support/ExitCodes.h"
#include "llvm/Support/FileSystem.h"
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
struct FilesToRemove {
  std::mutex Lock;
  std::vector<std::string> Paths;
};
} // namespace

static FilesToRemove &filesToRemove() {
  static FilesToRemove *Files = new FilesToRemove();
  return *Files;
}

static void removeFilesToRemove() {
  FilesToRemove &Files = filesToRemove();
  std::lock_guard<std::mutex> Guard(Files.Lock);
  for (const std::string &Path : Files.Paths) {
    sys::fs::file_status St;
    if (!sys::fs::status(Path, St) &&
        St.type() == sys::fs::file_type::regular_file)
      (void)sys::fs::remove(Path, true);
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
  (void)Context;
  removeFilesToRemove();
  llvm::sys::RunSignalHandlers();
}

void sys::RunInterruptHandlers() { removeFilesToRemove(); }

void llvm::sys::SetInterruptFunction(void (*IF)()) { (void)IF; }

void llvm::sys::SetInfoSignalFunction(void (*Handler)()) { (void)Handler; }

void llvm::sys::SetOneShotPipeSignalFunction(void (*Handler)()) {
  OneShotPipeSignalFunction.exchange(Handler);
}

void llvm::sys::DefaultOneShotPipeSignalHandler() { n_process_exit(EX_IOERR); }

void llvm::sys::CallOneShotPipeSignalHandler() {
  if (auto Handler = OneShotPipeSignalFunction.exchange(nullptr))
    Handler();
}

bool llvm::sys::RemoveFileOnSignal(StringRef Filename, std::string *ErrMsg) {
  (void)ErrMsg;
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
  (void)NeedsPOSIXUtilitySignalHandling;
  insertSignalHandler(FnPtr, Cookie);
}

static bool findModulesAndOffsets(void **StackTrace, int Depth,
                                  const char **Modules, intptr_t *Offsets,
                                  const char *MainExecutableName,
                                  StringSaver &StrPool) {
  const struct n_startup_frame *Sf = n_process_startup();
  if (!Sf || !Sf->process || !MainExecutableName || !*MainExecutableName)
    return false;
  struct n_frame *Frame = nullptr;
  uint64_t Bytes = 0;
  if (n_handle_query_all(Sf->process, N_TEXT(N_PROCESS_QUERY_IMAGES), &Frame,
                         &Bytes) < 0)
    return false;
  if (!n_frame_is(Frame, N_PROCESS_IMAGES_SCHEMA)) {
    n_free(Frame);
    return false;
  }
  const uint64_t Count = Frame->payload_bytes / sizeof(struct n_process_image);
  const auto *Images =
      static_cast<const struct n_process_image *>(n_frame_payload(Frame));
  const char *Module = StrPool.save(MainExecutableName).data();
  for (int I = 0; I < Depth; ++I) {
    Modules[I] = nullptr;
    Offsets[I] = 0;
    uint64_t Address = reinterpret_cast<uint64_t>(StackTrace[I]);
    for (uint64_t K = 0; K < Count; ++K) {
      if (Address >= Images[K].base &&
          Address - Images[K].base < Images[K].span) {
        Modules[I] = Module;
        Offsets[I] = static_cast<intptr_t>(Address - Images[K].base);
        break;
      }
    }
  }
  n_free(Frame);
  return true;
}

static bool printMarkupContext(raw_ostream &OS,
                               const char *MainExecutableName) {
  (void)OS;
  (void)MainExecutableName;
  return false;
}

void llvm::sys::PrintStackTrace(raw_ostream &OS, int Depth) {
  (void)OS;
  (void)Depth;
}

static void PrintStackTraceSignalHandler(void *) {
  sys::PrintStackTrace(llvm::errs());
}

void llvm::sys::DisableSystemDialogsOnCrash() {}

void llvm::sys::PrintStackTraceOnErrorSignal(StringRef Argv0,
                                             bool DisableCrashReporting) {
  (void)DisableCrashReporting;
  ::Argv0 = Argv0;
  AddSignalHandler(PrintStackTraceSignalHandler, nullptr);
}
