//===- Nocturne/Signals.inc - Nocturne Signals Implementation --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Nocturne has no signals. An app that faults ends, and the system reports
// where; one that is stopped (Ctrl+C in a terminal) just ends. Neither runs
// code of the app's, but neither leaves half of an output either: a document
// an app replaces (fs::CD_CreateAlways) keeps its old content until the new one
// is saved whole. What LLVM removes when it gives up (RunInterruptHandlers, as
// report_fatal_error does) it removes here.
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
// The documents RemoveFileOnSignal named, by complete path: the app's folder
// may change before they are removed.
struct FilesToRemove {
  std::mutex Lock;
  std::vector<std::string> Paths;
};
} // namespace

// Never destroyed: report_fatal_error may run while the app exits.
static FilesToRemove &filesToRemove() {
  static FilesToRemove *Files = new FilesToRemove();
  return *Files;
}

static void removeFilesToRemove() {
  FilesToRemove &Files = filesToRemove();
  std::lock_guard<std::mutex> Guard(Files.Lock);
  for (const std::string &Path : Files.Paths) {
    // Only a document: never a folder that took its name since.
    struct kabi_entry Entry;
    if (n_entry_info(Path.c_str(), &Entry) >= 0 &&
        Entry.kind == KABI_KIND_DOCUMENT)
      n_entry_remove(Path.c_str());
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

// There is no interrupt or information request for an app to answer.
void llvm::sys::SetInterruptFunction(void (*IF)()) {}

void llvm::sys::SetInfoSignalFunction(void (*Handler)()) {}

void llvm::sys::SetOneShotPipeSignalFunction(void (*Handler)()) {
  OneShotPipeSignalFunction.exchange(Handler);
}

void llvm::sys::DefaultOneShotPipeSignalHandler() { exit(EX_IOERR); }

// A write found that no one reads the channel any more.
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

// A program is one image, linked where it runs: an address is its own offset.
static bool findModulesAndOffsets(void **StackTrace, int Depth,
                                  const char **Modules, intptr_t *Offsets,
                                  const char *MainExecutableName,
                                  StringSaver &StrPool) {
  if (!MainExecutableName || !*MainExecutableName)
    return false;
  const char *Module = StrPool.save(MainExecutableName).data();
  for (int I = 0; I < Depth; ++I) {
    Modules[I] = Module;
    Offsets[I] = reinterpret_cast<intptr_t>(StackTrace[I]);
  }
  return true;
}

static bool printMarkupContext(raw_ostream &OS,
                               const char *MainExecutableName) {
  return false;
}

// Nocturne does not yet give an app the frames of its stack.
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
