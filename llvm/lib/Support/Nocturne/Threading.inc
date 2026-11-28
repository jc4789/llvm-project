//===- Nocturne/Threading.inc - Nocturne Threading Impl. -------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// スレッドは Nocturne のスレッド（n_thread_create）で、プロセスを分け合い、n_thread_create が返す番号で
// 名指す。CPU への置き方はスケジューラーが決め、アプリが CPU を選ぶことは無い。
//
//===----------------------------------------------------------------------===//

#include "llvm/ADT/BitVector.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/Twine.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/thread.h"
#include "Nocturne.h"

namespace llvm {

thread::native_handle_type
llvm_execute_on_thread_impl(thread::start_routine_type ThreadFunc, void *Arg,
                            std::optional<unsigned> StackSizeInBytes) {
  n_result Thread =
      n_thread_create(ThreadFunc, Arg, StackSizeInBytes.value_or(0));
  if (Thread < 0)
    report_fatal_error("n_thread_create failed: " +
                       Twine(sys::nocturne::resultText(Thread)));
  return static_cast<thread::native_handle_type>(Thread);
}

void llvm_thread_join_impl(thread::native_handle_type Thread) {
  n_result R = n_thread_join(Thread);
  if (R < 0)
    report_fatal_error("n_thread_join failed: " +
                       Twine(sys::nocturne::resultText(R)));
}

void llvm_thread_detach_impl(thread::native_handle_type Thread) {
  n_result R = n_thread_detach(Thread);
  if (R < 0)
    report_fatal_error("n_thread_detach failed: " +
                       Twine(sys::nocturne::resultText(R)));
}

thread::id llvm_thread_get_id_impl(thread::native_handle_type Thread) {
  return Thread;
}

thread::id llvm_thread_get_current_id_impl() { return n_thread_id(); }

} // namespace llvm

uint64_t llvm::get_threadid() { return n_thread_id(); }

// 系は 31 byte を越える名前を UTF-8 の並びを割らない所で切る（n_thread_name）。
uint32_t llvm::get_max_thread_name_length() { return 31; }

void llvm::set_thread_name(const Twine &Name) {
  SmallString<64> Storage;
  StringRef NameStr = Name.toStringRef(Storage);
  n_thread_name(NameStr.data(), NameStr.size());
}

// 系はスレッドの名前を読み返す API を持たない。
void llvm::get_thread_name(SmallVectorImpl<char> &Name) { Name.clear(); }

// 優先度を公平の級の重み（1 から N_SCHEDULE_WEIGHT_DEFAULT）に対応させる：Default は既定の重み、Low は既定の 8 分の 1
// （手の空いた CPU があれば走り、争えば既定のスレッドに譲る）、Background は一番小さい重み（ほかが欲しがる間は
// ほとんど走らない）。
llvm::SetThreadPriorityResult
llvm::set_thread_priority(ThreadPriority Priority) {
  uint64_t Weight = N_SCHEDULE_WEIGHT_DEFAULT;
  if (Priority == ThreadPriority::Low)
    Weight = N_SCHEDULE_WEIGHT_DEFAULT / 8;
  else if (Priority == ThreadPriority::Background)
    Weight = 1;
  return n_thread_schedule(0, N_SCHEDULE_FAIR, Weight) < 0
             ? SetThreadPriorityResult::FAILURE
             : SetThreadPriorityResult::SUCCESS;
}

// スケジューラーがスレッドを走らせる CPU。
static int computeHostNumHardwareThreads() {
  struct n_processors Info = {};
  Info.bytes = sizeof Info;
  if (n_cpu_info(&Info) < 0 || Info.scheduler == 0)
    return 1;
  return static_cast<int>(Info.scheduler);
}

void llvm::ThreadPoolStrategy::apply_thread_strategy(
    unsigned ThreadPoolNum) const {}

llvm::BitVector llvm::get_thread_affinity_mask() { return {}; }

unsigned llvm::get_cpus() { return 1; }

// 系は core とハードウェアのスレッドを分けて言わない。
int llvm::get_physical_cores() { return computeHostNumHardwareThreads(); }
