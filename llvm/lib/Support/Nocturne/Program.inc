//===- Nocturne/Program.inc - Nocturne Program Implementation --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// An app is launched with n_app_launch from its program's complete path, with
// its arguments, its environment and its input, output and log streams. The C
// library passes the launcher's folder, and the launcher says which streams
// reach a terminal (terminal). The app handle reports its end and result.
//
//===----------------------------------------------------------------------===//

#include "Nocturne.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/Support/Errc.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/raw_ostream.h"
#include <string>
#include <vector>

using namespace llvm;
using namespace sys;

ProcessInfo::ProcessInfo() : Pid(0), Process(-1), ReturnCode(0) {}

ErrorOr<std::string> sys::findProgramByName(StringRef Name,
                                            ArrayRef<StringRef> Paths) {
  assert(!Name.empty() && "Must have a name!");
  // A name with a folder in it names the program itself.
  if (Name.find_first_of("\\/:") != StringRef::npos)
    return std::string(Name);

  // There is no PATH: a program is in the system's folder or its app's.
  if (Paths.empty()) {
    std::string Program = nocturne::findProgram(Name);
    if (Program.empty())
      return errc::no_such_file_or_directory;
    return Program;
  }

  for (StringRef Path : Paths) {
    if (Path.empty())
      continue;
    SmallString<128> FilePath(Path);
    path::append(FilePath, Name);
    if (fs::can_execute(FilePath))
      return std::string(FilePath);
  }
  return errc::no_such_file_or_directory;
}

// The stream the app gets as Index (0 input, 1 output, 2 log) for a redirect:
// the document it names, or none when it is empty. Output starts the document
// over; the app writes at its end, so output and errors sent to one document
// follow each other.
static Expected<fs::file_t> openRedirect(StringRef Path, int Index) {
  if (Path.empty())
    return fs::kInvalidFile;
  if (Index == 0)
    return fs::openNativeFileForRead(Path);
  Expected<fs::file_t> H =
      fs::openNativeFileForWrite(Path, fs::CD_OpenAlways, fs::OF_None);
  if (!H)
    return H;
  if (std::error_code EC = fs::resize_file(*H, 0)) {
    fs::closeFile(*H);
    return errorCodeToError(EC);
  }
  return H;
}

static bool Execute(ProcessInfo &PI, StringRef Program,
                    ArrayRef<StringRef> Args,
                    std::optional<ArrayRef<StringRef>> Env,
                    ArrayRef<std::optional<StringRef>> Redirects,
                    unsigned MemoryLimit, std::string *ErrMsg,
                    BitVector *AffinityMask, bool DetachProcess) {
  assert(!AffinityMask && "Nocturne does not place an app on chosen CPUs");
  // Nocturne has no memory limit to set for an app, so MemoryLimit is unused.

  SmallString<256> Path;
  if (std::error_code EC = nocturne::completePath(Program, Path)) {
    nocturne::setErrMsg(ErrMsg, "cannot find '" + Program + "'", EC);
    return false;
  }

  // This app's own stream, a document a redirect names, or none (negative).
  int32_t Streams[3] = {n_input(), n_output(), n_log()};
  fs::file_t Opened[3] = {fs::kInvalidFile, fs::kInvalidFile,
                          fs::kInvalidFile};
  scope_exit CloseOpened([&] {
    for (fs::file_t H : Opened)
      if (H != fs::kInvalidFile)
        fs::closeFile(H);
  });
  for (int I = 0; I < 3; ++I) {
    if (Redirects.empty() || !Redirects[I])
      continue;
    Expected<fs::file_t> H = openRedirect(*Redirects[I], I);
    if (!H) {
      nocturne::setErrMsg(ErrMsg,
                          "cannot open '" + *Redirects[I] + "' for " +
                              (I ? "output" : "input"),
                          errorToErrorCode(H.takeError()));
      return false;
    }
    Streams[I] = Opened[I] = *H;
  }

  std::vector<std::string> Settings;
  if (Env)
    for (StringRef Setting : *Env)
      Settings.push_back(Setting.str());

  std::vector<std::string> ArgStrings(Args.begin(), Args.end());
  std::vector<const char *> Arguments, SettingPointers;
  for (const std::string &Arg : ArgStrings)
    Arguments.push_back(Arg.c_str());
  for (const std::string &Setting : Settings)
    SettingPointers.push_back(Setting.c_str());

  struct kabi_launch Launch = {};
  Launch.arguments = Arguments.data();
  Launch.environment = SettingPointers.data();
  Launch.argument_count = static_cast<uint32_t>(Arguments.size());
  Launch.environment_count = static_cast<uint32_t>(SettingPointers.size());
  Launch.input = Streams[0];
  Launch.output = Streams[1];
  Launch.log = Streams[2];
  Launch.interrupts = -1;
  // A detached app is not part of this app's terminal session. A redirected
  // stream is a document, not this app's terminal.
  if (!DetachProcess)
    Launch.terminal = n_launch_terminal(&Launch);
  n_handle App = n_app_launch(Path.c_str(), &Launch);
  if (App < 0) {
    nocturne::setErrMsg(ErrMsg, "cannot launch '" + Program + "'",
                        nocturne::errorCode(App));
    return false;
  }

  PI.Pid = n_app_id(App);
  PI.Process = App;
  return true;
}

ProcessInfo llvm::sys::Wait(const ProcessInfo &PI,
                            std::optional<unsigned> SecondsToWait,
                            std::string *ErrMsg,
                            std::optional<ProcessStatistics> *ProcStat,
                            bool Polling) {
  assert(PI.Pid && "invalid pid to wait on, process not started?");
  // Nocturne does not tell what an app took to run.
  if (ProcStat)
    ProcStat->reset();

  // The wait's deadline is a moment on the monotonic clock: none without
  // SecondsToWait, and 0 (a moment past) looks without waiting.
  uint64_t Deadline =
      !SecondsToWait ? KABI_CLOCK_NEVER
      : *SecondsToWait
          ? n_clock_after(uint64_t(*SecondsToWait) * KABI_NS_PER_S)
          : 0;
  struct kabi_app_end End;
  n_result R = n_app_result(PI.Process, Deadline, &End);
  if (R == -KABI_ERR_NOT_READY || (R == -KABI_ERR_TIMEOUT && Polling))
    return ProcessInfo(); // It is still running.

  ProcessInfo WaitResult = PI;
  if (R == -KABI_ERR_TIMEOUT) {
    // Stop it and the apps it launched, and wait for its end.
    n_app_stop(PI.Process, KABI_APP_STOP_TREE);
    n_app_result(PI.Process, KABI_CLOCK_NEVER, nullptr);
    n_handle_close(PI.Process);
    if (ErrMsg)
      *ErrMsg = "Child timed out";
    WaitResult.ReturnCode = -2;
    return WaitResult;
  }
  n_handle_close(PI.Process);
  if (R < 0) {
    nocturne::setErrMsg(ErrMsg, "Error waiting for child process",
                        nocturne::errorCode(R));
    WaitResult.ReturnCode = -1;
    return WaitResult;
  }
  if (End.kind == KABI_APP_END_EXITED) {
    WaitResult.ReturnCode = End.exited.code;
    return WaitResult;
  }
  // It did not end itself: a fault, an abort, a stop. As with a signal on
  // other systems, the message says how it ended and the result is -2.
  if (ErrMsg) {
    char Said[256];
    n_app_end_text(Said, sizeof Said, &End);
    *ErrMsg = Said;
  }
  WaitResult.ReturnCode = -2;
  return WaitResult;
}

std::error_code llvm::sys::ChangeStdinMode(fs::OpenFlags Flags) {
  return std::error_code();
}

std::error_code llvm::sys::ChangeStdoutMode(fs::OpenFlags Flags) {
  return std::error_code();
}

// Documents and channels carry bytes as they are; text is not translated.
std::error_code llvm::sys::ChangeStdinToBinary() { return std::error_code(); }

std::error_code llvm::sys::ChangeStdoutToBinary() { return std::error_code(); }

std::error_code
llvm::sys::writeFileWithEncoding(StringRef FileName, StringRef Contents,
                                 WindowsEncodingMethod Encoding /*unused*/) {
  std::error_code EC;
  raw_fd_ostream OS(FileName, EC, fs::OF_None);
  if (EC)
    return EC;
  OS << Contents;
  OS.close();
  EC = OS.error();
  OS.clear_error();
  return EC;
}

bool llvm::sys::commandLineFitsWithinSystemLimits(StringRef Program,
                                                  ArrayRef<StringRef> Args) {
  // The arguments take a string and a pointer each; leave the settings half
  // of the room the launch has for both.
  uint64_t Bytes = 8;
  for (StringRef Arg : Args)
    Bytes += Arg.size() + 1 + 8;
  return Bytes <= KABI_LAUNCH_MAX_BYTES / 2;
}
