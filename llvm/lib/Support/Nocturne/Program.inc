//===- Nocturne/Program.inc - Nocturne Program Implementation --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// アプリは、プログラムの完全なパスから n_app_launch で起動し、引数、環境、入力と出力と記録の流れを渡す。
// 引数と環境は、項ごとに後ろに 0 の byte を置いて並べた文。今のフォルダーは起動元のもの、どの流れが端末へ
// つながるかは起動元が言う（n_launch_terminal）。アプリのハンドルが終わりと結果を知らせる。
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
  // フォルダーを含む名前は、プログラムそのものを名指す。
  if (Name.find_first_of("\\/:") != StringRef::npos)
    return std::string(Name);

  // PATH は無い：プログラムはパッケージが宣言するコマンドの名前で引く（n_find_program）。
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

// 付け替え（redirect）で子が Index（0 は入力、1 は出力、2 は記録）として受ける流れ：名指した文書か、空なら
// 無し。出力は文書を空にしてから始める。子は終わりに書くので、同じ文書に送った出力と誤りは後ろへ続く。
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

// 項を、それぞれ後ろに 0 の byte を置いて並べた文。
template <typename Range> static std::string packStrings(const Range &Items) {
  std::string Packed;
  for (const auto &Item : Items) {
    Packed.append(Item.data(), Item.size());
    Packed.push_back('\0');
  }
  return Packed;
}

// このアプリの起動の環境の全部（子が環境を継ぐ時）。
static std::string inheritedEnvironment() {
  std::string Packed;
  for (size_t I = 0, N = n_environment_count(); I < N; ++I) {
    Packed += nocturne::outText([I](char *Text, size_t Capacity) {
      return n_environment(I, Text, Capacity);
    });
    Packed.push_back('\0');
  }
  return Packed;
}

static bool Execute(ProcessInfo &PI, StringRef Program,
                    ArrayRef<StringRef> Args,
                    std::optional<ArrayRef<StringRef>> Env,
                    ArrayRef<std::optional<StringRef>> Redirects,
                    unsigned MemoryLimit, std::string *ErrMsg,
                    BitVector *AffinityMask, bool DetachProcess) {
  assert(!AffinityMask && "Nocturne does not place an app on chosen CPUs");
  // 系はアプリの記憶の上限を決める API を持たないので、MemoryLimit は使わない。

  SmallString<256> Path;
  if (std::error_code EC = nocturne::completePath(Program, Path)) {
    nocturne::setErrMsg(ErrMsg, "cannot find '" + Program + "'", EC);
    return false;
  }

  // このアプリ自身の流れか、付け替えが名指す文書か、無し（負）。
  n_handle Streams[3] = {{-1}, {-1}, {-1}};
  n_input(&Streams[0]);
  n_output(&Streams[1]);
  n_log(&Streams[2]);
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
    Opened[I] = *H;
    Streams[I] = n_handle{*H};
  }

  std::string Arguments = packStrings(Args);
  std::string Environment = Env ? packStrings(*Env) : inheritedEnvironment();

  struct n_launch Launch = {};
  Launch.bytes = sizeof Launch;
  Launch.arguments = Arguments.data();
  Launch.arguments_bytes = Arguments.size();
  Launch.environment = Environment.data();
  Launch.environment_bytes = Environment.size();
  Launch.input = Streams[0];
  Launch.output = Streams[1];
  Launch.log = Streams[2];
  Launch.interrupts = n_handle{-1};
  Launch.identity_grant = n_handle{-1};
  Launch.table = n_handle{-1};
  // 切り離したアプリは、このアプリの端末の仕事に入らない。付け替えた流れは文書で、このアプリの端末ではない。
  if (!DetachProcess)
    Launch.terminal = n_launch_terminal(Streams[0], Streams[1], Streams[2]);
  n_app App;
  n_result R = n_app_launch(Path.data(), Path.size(), &Launch, &App);
  if (R < 0) {
    nocturne::setErrMsg(ErrMsg, "cannot launch '" + Program + "'",
                        nocturne::errorCode(R));
    return false;
  }

  uint64_t Id = 0;
  n_app_id(App, &Id);
  PI.Pid = static_cast<procid_t>(Id);
  PI.Process = App.handle;
  return true;
}

ProcessInfo llvm::sys::Wait(const ProcessInfo &PI,
                            std::optional<unsigned> SecondsToWait,
                            std::string *ErrMsg,
                            std::optional<ProcessStatistics> *ProcStat,
                            bool Polling) {
  assert(PI.Pid && "invalid pid to wait on, process not started?");
  const n_app App{PI.Process};
  // アプリが走るのに使ったものを、系は待つ側に言わない。
  if (ProcStat)
    ProcStat->reset();

  // 待ちの締め切りは単調時計の上の時刻：SecondsToWait が無ければ終わり無し、0（過ぎた時刻）は待たずに見る。
  uint64_t Deadline =
      !SecondsToWait ? N_CLOCK_NEVER
      : *SecondsToWait
          ? n_clock_after(uint64_t(*SecondsToWait) * 1000000000)
          : 0;
  struct n_app_end End = {};
  End.bytes = sizeof End;
  n_result R = n_app_result(App, Deadline, &End);
  if (R == -N_ERR_NOT_READY || (R == -N_ERR_TIMEOUT && Polling))
    return ProcessInfo(); // まだ走っている。

  ProcessInfo WaitResult = PI;
  if (R == -N_ERR_TIMEOUT) {
    // それと、それが起動したアプリを止め、終わりを待つ。
    n_app_stop(App, N_APP_STOP_OPTIONS_TREE);
    n_app_result(App, N_CLOCK_NEVER, &End);
    n_handle_close(n_handle{PI.Process});
    if (ErrMsg)
      *ErrMsg = "Child timed out";
    WaitResult.ReturnCode = -2;
    return WaitResult;
  }
  n_handle_close(n_handle{PI.Process});
  if (R < 0) {
    nocturne::setErrMsg(ErrMsg, "Error waiting for child process",
                        nocturne::errorCode(R));
    WaitResult.ReturnCode = -1;
    return WaitResult;
  }
  if (End.kind == N_APP_END_KIND_EXITED) {
    WaitResult.ReturnCode = End.exited.code;
    return WaitResult;
  }
  // 自分で終わらなかった：fault、打ち切り、止め。ほかの系のシグナルと同じく、文は終わり方を言い、結果は -2。
  if (ErrMsg)
    *ErrMsg = nocturne::outText([&End](char *Text, size_t Capacity) {
      return n_app_end_text(&End, Text, Capacity);
    });
  WaitResult.ReturnCode = -2;
  return WaitResult;
}

std::error_code llvm::sys::ChangeStdinMode(fs::OpenFlags Flags) {
  return std::error_code();
}

std::error_code llvm::sys::ChangeStdoutMode(fs::OpenFlags Flags) {
  return std::error_code();
}

// 文書とチャネルはバイトをそのまま運び、文字を訳さない。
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
  // 起動の上限（N_LAUNCH_MAX_BYTES）は、パス、今のフォルダー、引数と環境の文に、項ごとの 8 byte を足して数える。
  // パスと引数で半分までにして、残りを環境とフォルダーに残す。
  uint64_t Bytes = Program.size() + 1 + 8;
  for (StringRef Arg : Args)
    Bytes += Arg.size() + 1 + 8;
  return Bytes <= N_LAUNCH_MAX_BYTES / 2;
}
