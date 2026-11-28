//===- Nocturne/Process.inc - Nocturne Process Implementation --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// アプリは環境を getenv で読む。入力、出力、記録は起動元が名指した流れ（n_input、n_output、n_log）で、
// どれが端末へつながるかは起動元が言う。端末は ANSI のエスケープの並びを読む。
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

// x86-64 の頁の大きさ（AMD64 APM Vol.2 の 5.1）。契約は頁の大きさを名指さず、Nocturne の予約と commit と
// 保護は、この頁の倍数で働く。
Expected<unsigned> Process::getPageSize() { return 4096; }

size_t Process::GetMallocUsage() {
  size_t Heap = 0, Used = 0;
  n_heap_usage(&Heap, &Used);
  return Used;
}

// 系はアプリのスレッドが使った CPU の時間を一つの数で返し（n_app_cpu_ns）、利用者の時間とカーネルの時間を
// 分けない。
void Process::GetTimeUsage(TimePoint<> &elapsed,
                           std::chrono::nanoseconds &user_time,
                           std::chrono::nanoseconds &sys_time) {
  elapsed = std::chrono::system_clock::now();
  user_time = std::chrono::nanoseconds(n_app_cpu_ns());
  sys_time = std::chrono::nanoseconds::zero();
}

// 系はコアのファイルを書かない。
void Process::PreventCoreFiles() { coreFilesPrevented = true; }

std::optional<std::string> Process::GetEnv(StringRef Name) {
  std::string NameStr = Name.str();
  const char *Val = ::getenv(NameStr.c_str());
  if (!Val)
    return std::nullopt;
  return std::string(Val);
}

// 起動元が渡さなかった流れは無い：読み書きは失敗し、代わりのハンドルは無い。
std::error_code Process::FixupStandardFileDescriptors() {
  return std::error_code();
}

std::error_code Process::SafelyCloseFileDescriptor(int FD) {
  return nocturne::close(FD);
}

// 入力、出力、記録の流れのハンドルの番号。無ければ -1。
static int standardStream(n_result (*Get)(n_handle *)) {
  n_handle H;
  return Get(&H) < 0 ? -1 : H.handle;
}

bool Process::StandardInIsUserInput() {
  return FileDescriptorIsDisplayed(standardStream(n_input));
}

bool Process::StandardOutIsDisplayed() {
  return FileDescriptorIsDisplayed(standardStream(n_output));
}

bool Process::StandardErrIsDisplayed() {
  return FileDescriptorIsDisplayed(standardStream(n_log));
}

bool Process::FileDescriptorIsDisplayed(int fd) {
  return fd >= 0 && n_terminal(n_handle{fd});
}

// 流れがつながる端末の今の升の列の数。端末でなければ 0。
static unsigned terminalColumns(int fd) {
  struct n_terminal_grid Grid = {};
  if (fd < 0 || n_terminal_size(n_handle{fd}, &Grid) < 0)
    return 0;
  return Grid.columns;
}

unsigned Process::StandardOutColumns() {
  return terminalColumns(standardStream(n_output));
}

unsigned Process::StandardErrColumns() {
  return terminalColumns(standardStream(n_log));
}

bool Process::FileDescriptorHasColors(int fd) {
  return FileDescriptorIsDisplayed(fd);
}

bool Process::StandardOutHasColors() {
  return FileDescriptorHasColors(standardStream(n_output));
}

bool Process::StandardErrHasColors() {
  return FileDescriptorHasColors(standardStream(n_log));
}

void Process::UseANSIEscapeCodes(bool /*enable*/) {
  // 端末はいつも ANSI のエスケープの並びを読む。
}

bool Process::ColorNeedsFlush() {
  // 色は出力の中のエスケープの並び。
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
  if (n_random(reinterpret_cast<uint8_t *>(&Number), sizeof(Number)) < 0)
    report_fatal_error("n_random failed");
  return Number;
}

[[noreturn]] void Process::ExitNoCleanup(int RetCode) { _Exit(RetCode); }
