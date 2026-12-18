//===- Nocturne/Program.inc - Nocturne Program Implementation --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// プログラムの起動と待機を現行 64 bit ネイティブ ABI（n_process_launch、
// N_COMMAND_START_SCHEMA、completion_queue 見張り、N_PROCESS_QUERY_END）で
// 実装する。環境変数・端末フラグ・POSIX パイプは持たない。
//
//===----------------------------------------------------------------------===//

#include "Nocturne.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/Support/Errc.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/raw_ostream.h"
#include <string>
#include <vector>

using namespace llvm;
using namespace sys;

ProcessInfo::ProcessInfo() : Pid(0), Process(0), ReturnCode(0) {}

ErrorOr<std::string> sys::findProgramByName(StringRef Name,
                                            ArrayRef<StringRef> Paths) {
  assert(!Name.empty() && "Must have a name!");
  if (Name.find_first_of("\\/:") != StringRef::npos)
    return std::string(Name);

  for (StringRef Path : Paths) {
    if (Path.empty())
      continue;
    SmallString<128> FilePath(Path);
    path::append(FilePath, Name);
    if (fs::can_execute(FilePath))
      return std::string(FilePath);
  }

  // 探索パス未指定時は自プログラムノード内から探す。
  const struct n_startup_frame *Sf = n_process_startup();
  if (Sf && Sf->program) {
    std::string Base;
    if (nocturne::queryHandlePath(Sf->program, Base) >= 0 && !Base.empty()) {
      SmallString<256> Candidate(Base);
      path::append(Candidate, Name);
      if (fs::can_execute(Candidate))
        return std::string(Candidate);
      Candidate += ".NOS";
      if (fs::can_execute(Candidate))
        return std::string(Candidate);
    }
  }
  return errc::no_such_file_or_directory;
}

static bool Execute(ProcessInfo &PI, StringRef Program,
                    ArrayRef<StringRef> Args,
                    std::optional<ArrayRef<StringRef>> Env,
                    ArrayRef<std::optional<StringRef>> Redirects,
                    unsigned MemoryLimit, std::string *ErrMsg,
                    BitVector *AffinityMask, bool DetachProcess) {
  (void)Env;
  (void)Redirects;
  (void)MemoryLimit;
  (void)DetachProcess;
  assert(!AffinityMask && "Nocturne does not place an app on chosen CPUs");

  const struct n_startup_frame *Sf = n_process_startup();
  if (!Sf || !Sf->job) {
    nocturne::setErrMsg(ErrMsg, "cannot launch '" + Program + "'",
                        make_error_code(errc::operation_not_permitted));
    return false;
  }

  SmallString<256> FullPath;
  if (std::error_code EC = nocturne::completePath(Program, FullPath)) {
    nocturne::setErrMsg(ErrMsg, "cannot find '" + Program + "'", EC);
    return false;
  }

  nocturne::OwnedHandle Parent;
  std::string Leaf;
  n_result R = nocturne::openStoreParent(
      FullPath, N_STORE_ACCESS_READ | N_STORE_ACCESS_LAUNCH, Parent, Leaf);
  if (R < 0) {
    nocturne::setErrMsg(ErrMsg, "cannot open program node for '" + Program + "'",
                        nocturne::errorCode(R));
    return false;
  }

  // 親の起動フレームが持つ転送可能ハンドルとコマンド起動属性を引き継ぐ。
  std::vector<n_handle> XferHandles;
  std::vector<uint64_t> Remap(Sf->handle_count, 0);
  auto HasTransfer = [](n_handle H) -> bool {
    if (!H)
      return false;
    struct n_frame *TF = nullptr;
    if (nocturne::queryFrame(H, N_TEXT(N_QUERY_TYPE), N_TYPE_SCHEMA,
                             sizeof(struct n_type_answer), &TF) < 0)
      return false;
    const auto *TA =
        static_cast<const struct n_type_answer *>(n_frame_payload(TF));
    bool Ok = (TA->access & N_ACCESS_TRANSFER) != 0;
    n_free(TF);
    return Ok;
  };
  for (uint64_t I = 0; I < Sf->handle_count; ++I) {
    if (HasTransfer(Sf->handles[I])) {
      XferHandles.push_back(Sf->handles[I]);
      Remap[I] = XferHandles.size();
    }
  }
  auto RemapIdx = [&](uint64_t Old) -> uint64_t {
    return (Old > 0 && Old <= Remap.size()) ? Remap[Old - 1] : 0;
  };
  const struct n_command_start *ParentStart = nullptr;
  if (Sf->frame && n_frame_fits(Sf->frame, Sf->frame_bytes) &&
      n_frame_is(Sf->frame, N_COMMAND_START_SCHEMA) &&
      Sf->frame->payload_bytes >= sizeof(struct n_command_start)) {
    ParentStart =
        static_cast<const struct n_command_start *>(n_frame_payload(Sf->frame));
  }

  // 引数を構造化コマンド起動 NFrame（N_COMMAND_START_SCHEMA）として組み立てる。
  uint64_t Extra = Args.size() * sizeof(struct n_command_arg);
  for (StringRef A : Args)
    Extra += (A.size() + 7) & ~uint64_t(7);
  SmallString<256> Cwd;
  (void)fs::current_path(Cwd);
  Extra += (Cwd.size() + 7) & ~uint64_t(7);

  struct n_frame_build B = {};
  auto *Start = static_cast<struct n_command_start *>(
      n_frame_build_begin(&B, sizeof(struct n_command_start), Extra));
  if (!Start) {
    nocturne::setErrMsg(ErrMsg, "cannot allocate launch frame",
                        make_error_code(errc::not_enough_memory));
    return false;
  }
  if (ParentStart) {
    Start->cwd = RemapIdx(ParentStart->cwd);
    Start->out = RemapIdx(ParentStart->out);
    Start->in = RemapIdx(ParentStart->in);
    Start->ctrl = RemapIdx(ParentStart->ctrl);
    Start->volume = RemapIdx(ParentStart->volume);
  }
  struct n_frame_slice ArgsSlice = {};
  if (!Args.empty()) {
    auto *ArgItems = static_cast<struct n_command_arg *>(n_frame_build_room(
        &B, sizeof(struct n_command_arg), Args.size(), &ArgsSlice));
    if (!ArgItems) {
      n_free(B.payload);
      nocturne::setErrMsg(ErrMsg, "cannot build launch args",
                          make_error_code(errc::not_enough_memory));
      return false;
    }
    for (size_t I = 0; I < Args.size(); ++I) {
      ArgItems[I] = {};
      ArgItems[I].kind = N_COMMAND_ARG_TEXT;
      ArgItems[I].text = n_frame_build_text(&B, nocturne::textOf(Args[I]));
    }
  }
  Start->args = ArgsSlice;
  if (!Cwd.empty())
    Start->cwd_path = n_frame_build_text(&B, nocturne::textOf(Cwd));

  struct n_frame *LaunchFrame = nullptr;
  uint64_t LaunchFrameBytes = 0;
  R = n_frame_build_end(&B, N_COMMAND_START_SCHEMA, nullptr, 0, &LaunchFrame,
                        &LaunchFrameBytes);
  if (R < 0) {
    nocturne::setErrMsg(ErrMsg, "cannot finalize launch frame",
                        nocturne::errorCode(R));
    return false;
  }

  struct n_launch Launch = {};
  Launch.bytes = sizeof Launch;
  Launch.program = Parent.H;
  Launch.job = Sf->job;
  Launch.frame = LaunchFrame;
  Launch.frame_bytes = LaunchFrameBytes;
  Launch.handles = XferHandles.empty() ? nullptr : XferHandles.data();
  Launch.handle_count = XferHandles.size();
  Launch.image = nocturne::textOf(Leaf);

  n_handle Proc = 0;
  R = n_process_launch(&Launch, &Proc);
  n_free(LaunchFrame);
  if (R < 0) {
    nocturne::setErrMsg(ErrMsg, "cannot launch '" + Program + "'",
                        nocturne::errorCode(R));
    return false;
  }

  uint64_t ProcNum = 0;
  struct n_frame *InfoFrame = nullptr;
  if (nocturne::queryFrame(Proc, N_TEXT(N_PROCESS_QUERY_INFO),
                           N_PROCESS_INFO_SCHEMA, sizeof(struct n_process_info),
                           &InfoFrame) >= 0) {
    const auto *Info =
        static_cast<const struct n_process_info *>(n_frame_payload(InfoFrame));
    ProcNum = Info->number;
    n_free(InfoFrame);
  }
  PI.Pid = ProcNum ? ProcNum : static_cast<procid_t>(Proc);
  PI.Process = Proc;
  return true;
}

ProcessInfo llvm::sys::Wait(const ProcessInfo &PI,
                            std::optional<unsigned> SecondsToWait,
                            std::string *ErrMsg,
                            std::optional<ProcessStatistics> *ProcStat,
                            bool Polling) {
  assert(PI.Process && "invalid process handle to wait on");
  const n_handle Proc = PI.Process;
  if (ProcStat)
    ProcStat->reset();

  const struct n_startup_frame *Sf = n_process_startup();
  n_handle Job = Sf ? Sf->job : 0;
  n_handle Cq = 0;
  n_result R =
      n_object_create(N_TEXT(N_TYPE_COMPLETION_QUEUE), Job, nullptr, &Cq);
  if (R < 0) {
    nocturne::setErrMsg(ErrMsg, "Error creating completion_queue",
                        nocturne::errorCode(R));
    ProcessInfo Fail = PI;
    Fail.ReturnCode = -1;
    return Fail;
  }

  uint64_t Deadline =
      !SecondsToWait
          ? N_CLOCK_NEVER
          : *SecondsToWait
                ? n_clock_after(uint64_t(*SecondsToWait) * N_NS_PER_S)
                : 0;

  R = n_handle_watch(Proc, N_PROCESS_ENDED, Cq, 1);
  if (R >= 0) {
    struct n_completion Ev = {};
    R = n_cq_wait(Cq, &Ev, 1, 1, Deadline);
  }

  if ((R == -N_ERR_NOT_READY || R == -N_ERR_TIMEOUT) && Polling) {
    n_handle_close(Cq);
    return ProcessInfo();
  }

  ProcessInfo WaitResult = PI;
  if (R == -N_ERR_TIMEOUT) {
    (void)n_handle_call(Proc, N_PROCESS_TERMINATE, nullptr, 0);
    struct n_completion Ev = {};
    (void)n_cq_wait(Cq, &Ev, 1, 1, N_CLOCK_NEVER);
    n_handle_close(Cq);
    n_handle_close(Proc);
    if (ErrMsg)
      *ErrMsg = "Child timed out";
    WaitResult.ReturnCode = -2;
    return WaitResult;
  }
  n_handle_close(Cq);

  if (R < 0 && R != -N_ERR_CLOSED) {
    n_handle_close(Proc);
    nocturne::setErrMsg(ErrMsg, "Error waiting for child process",
                        nocturne::errorCode(R));
    WaitResult.ReturnCode = -1;
    return WaitResult;
  }

  struct n_frame *EndFrame = nullptr;
  R = nocturne::queryFrame(Proc, N_TEXT(N_PROCESS_QUERY_END),
                           N_PROCESS_END_SCHEMA, sizeof(struct n_process_end),
                           &EndFrame);
  n_handle_close(Proc);
  if (R < 0) {
    nocturne::setErrMsg(ErrMsg, "Error querying child process end",
                        nocturne::errorCode(R));
    WaitResult.ReturnCode = -1;
    return WaitResult;
  }
  const auto *End =
      static_cast<const struct n_process_end *>(n_frame_payload(EndFrame));
  if (End->kind == N_PROCESS_EXITED) {
    WaitResult.ReturnCode = static_cast<int>(End->code);
  } else {
    if (ErrMsg)
      *ErrMsg = "Child ended abnormally (kind=" + std::to_string(End->kind) +
                ")";
    WaitResult.ReturnCode = -2;
  }
  n_free(EndFrame);
  return WaitResult;
}

std::error_code llvm::sys::ChangeStdinMode(fs::OpenFlags Flags) {
  (void)Flags;
  return std::error_code();
}

std::error_code llvm::sys::ChangeStdoutMode(fs::OpenFlags Flags) {
  (void)Flags;
  return std::error_code();
}

std::error_code llvm::sys::ChangeStdinToBinary() { return std::error_code(); }

std::error_code llvm::sys::ChangeStdoutToBinary() { return std::error_code(); }

std::error_code
llvm::sys::writeFileWithEncoding(StringRef FileName, StringRef Contents,
                                 WindowsEncodingMethod Encoding /*unused*/) {
  (void)Encoding;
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
  (void)Program;
  (void)Args;
  return true;
}
