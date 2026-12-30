//===- Nocturne/Process.inc - Nocturne Process Implementation --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Nocturne には環境変数・テレタイプ・ANSI エスケープ・標準入出力 fd は無い。
// プロセス番号・使用時間・ページ数・乱数・即時終了を core.NLIB で直接実装する。
//
//===----------------------------------------------------------------------===//

#include "Nocturne.h"
#include "llvm/Support/ErrorHandling.h"
#include <cstdlib>
#include <optional>

using namespace llvm;
using namespace sys;

Process::Pid Process::getProcessId() {
  static Pid CachedPid = 0;
  if (CachedPid)
    return CachedPid;
  const struct n_startup_frame *Sf = n_process_startup();
  if (!Sf || !Sf->process)
    return 0;
  struct n_process_info Info;
  if (N_QUERY_READ(Sf->process, N_TEXT(N_PROCESS_QUERY_INFO),
                   N_PROCESS_INFO_SCHEMA, &Info) >= 0)
    CachedPid = static_cast<Pid>(Info.number);
  return CachedPid;
}

Expected<unsigned> Process::getPageSize() {
  return static_cast<unsigned>(n_memory_page_bytes());
}

size_t Process::GetMallocUsage() {
  const struct n_startup_frame *Sf = n_process_startup();
  if (!Sf || !Sf->process)
    return 0;
  struct n_process_usage Usage;
  if (N_QUERY_READ(Sf->process, N_TEXT(N_PROCESS_QUERY_USAGE),
                   N_PROCESS_USAGE_SCHEMA, &Usage) < 0)
    return 0;
  return static_cast<size_t>(Usage.private_pages * n_memory_page_bytes());
}

void Process::GetTimeUsage(TimePoint<> &elapsed,
                           std::chrono::nanoseconds &user_time,
                           std::chrono::nanoseconds &sys_time) {
  elapsed = std::chrono::system_clock::now();
  user_time = std::chrono::nanoseconds::zero();
  sys_time = std::chrono::nanoseconds::zero();
  const struct n_startup_frame *Sf = n_process_startup();
  if (!Sf || !Sf->process)
    return;
  struct n_process_usage Usage;
  if (N_QUERY_READ(Sf->process, N_TEXT(N_PROCESS_QUERY_USAGE),
                   N_PROCESS_USAGE_SCHEMA, &Usage) >= 0)
    user_time = std::chrono::nanoseconds(Usage.cpu_ns);
}

// コアダンプファイルは書かない。
void Process::PreventCoreFiles() { coreFilesPrevented = true; }

// Nocturne に環境変数は無い。
std::optional<std::string> Process::GetEnv(StringRef Name) {
  (void)Name;
  return std::nullopt;
}

std::error_code Process::FixupStandardFileDescriptors() {
  return std::error_code();
}

std::error_code Process::SafelyCloseFileDescriptor(int FD) {
  return nocturne::finishFile(FD, /*Whole=*/true);
}

// Nocturne はテレタイプ・文字セル端末・ANSI エスケープを持たない。
bool Process::StandardInIsUserInput() { return false; }
bool Process::StandardOutIsDisplayed() { return false; }
bool Process::StandardErrIsDisplayed() { return false; }
bool Process::FileDescriptorIsDisplayed(int fd) {
  (void)fd;
  return false;
}
unsigned Process::StandardOutColumns() { return 0; }
unsigned Process::StandardErrColumns() { return 0; }
bool Process::FileDescriptorHasColors(int fd) {
  (void)fd;
  return false;
}
bool Process::StandardOutHasColors() { return false; }
bool Process::StandardErrHasColors() { return false; }
void Process::UseANSIEscapeCodes(bool /*enable*/) {}
bool Process::ColorNeedsFlush() { return false; }

const char *Process::OutputColor(char code, bool bold, bool bg) {
  (void)code;
  (void)bold;
  (void)bg;
  (void)colorcodes;
  return "";
}
const char *Process::OutputBold(bool bg) {
  (void)bg;
  return "";
}
const char *Process::OutputReverse() { return ""; }
const char *Process::ResetColor() { return ""; }

unsigned llvm::sys::Process::GetRandomNumber() {
  unsigned Number = 0;
  if (n_random(reinterpret_cast<uint8_t *>(&Number), sizeof(Number)) < 0)
    report_fatal_error("n_random failed");
  return Number;
}

[[noreturn]] void Process::ExitNoCleanup(int RetCode) {
  n_process_exit_now(static_cast<int64_t>(RetCode));
}
