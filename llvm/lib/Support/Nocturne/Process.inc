//===- Nocturne/Process.inc - Nocturne Process Implementation --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// An app reads its environment with getenv. Its input, output and log are the
// streams its launcher named (n_input, n_output, n_log), and the launcher says
// which of them reach a terminal, which understands ANSI escape codes.
//
//===----------------------------------------------------------------------===//

#include "Nocturne.h"
#include "llvm/Support/ErrorHandling.h"
#include <cstdlib>
#include <optional>

using namespace llvm;
using namespace sys;

Process::Pid Process::getProcessId() {
  return static_cast<Pid>(n_app_self());
}

Expected<unsigned> Process::getPageSize() { return KABI_PAGE_SIZE; }

size_t Process::GetMallocUsage() {
  size_t Heap = 0, Used = 0;
  malloc_usage(&Heap, &Used);
  return Used;
}

// Nocturne does not tell an app the CPU time it has taken.
void Process::GetTimeUsage(TimePoint<> &elapsed,
                           std::chrono::nanoseconds &user_time,
                           std::chrono::nanoseconds &sys_time) {
  elapsed = std::chrono::system_clock::now();
  user_time = std::chrono::nanoseconds::zero();
  sys_time = std::chrono::nanoseconds::zero();
}

// Nocturne writes no core files.
void Process::PreventCoreFiles() { coreFilesPrevented = true; }

std::optional<std::string> Process::GetEnv(StringRef Name) {
  std::string NameStr = Name.str();
  const char *Val = ::getenv(NameStr.c_str());
  if (!Val)
    return std::nullopt;
  return std::string(Val);
}

// A stream the launcher left out is none: reading or writing it fails, and no
// handle stands in for it.
std::error_code Process::FixupStandardFileDescriptors() {
  return std::error_code();
}

std::error_code Process::SafelyCloseFileDescriptor(int FD) {
  return nocturne::close(FD);
}

bool Process::StandardInIsUserInput() {
  return FileDescriptorIsDisplayed(n_input());
}

bool Process::StandardOutIsDisplayed() {
  return FileDescriptorIsDisplayed(n_output());
}

bool Process::StandardErrIsDisplayed() {
  return FileDescriptorIsDisplayed(n_log());
}

bool Process::FileDescriptorIsDisplayed(int fd) { return n_terminal(fd); }

// The terminal does not tell its size to the apps it runs.
unsigned Process::StandardOutColumns() { return 0; }

unsigned Process::StandardErrColumns() { return 0; }

bool Process::FileDescriptorHasColors(int fd) { return n_terminal(fd); }

bool Process::StandardOutHasColors() {
  return FileDescriptorHasColors(n_output());
}

bool Process::StandardErrHasColors() { return FileDescriptorHasColors(n_log()); }

void Process::UseANSIEscapeCodes(bool /*enable*/) {
  // The terminal always takes ANSI escape codes.
}

bool Process::ColorNeedsFlush() {
  // No, colors are escape codes in the output.
  return false;
}

const char *Process::OutputColor(char code, bool bold, bool bg) {
  return colorcodes[bg ? 1 : 0][bold ? 1 : 0][code & 15];
}

const char *Process::OutputBold(bool bg) { return "\033[1m"; }

const char *Process::OutputReverse() { return "\033[7m"; }

const char *Process::ResetColor() { return "\033[0m"; }

unsigned llvm::sys::Process::GetRandomNumber() {
  unsigned Number = 0;
  if (n_random(&Number, sizeof(Number)) < 0)
    report_fatal_error("n_random failed");
  return Number;
}

[[noreturn]] void Process::ExitNoCleanup(int RetCode) { _Exit(RetCode); }
