//===- Nocturne/Threading.inc - Nocturne Threading Impl. -------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// スレッドは現行 64 bit ネイティブ ABI（n_thread_create、N_THREAD_*、
// completion_queue 見張り）で実装する。
//
//===----------------------------------------------------------------------===//

#include "Nocturne.h"
#include "llvm/ADT/BitVector.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/Twine.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/thread.h"
#include <memory>

namespace llvm {

namespace {

struct ThreadTrampoline {
  thread::start_routine_type Func;
  void *Arg;
};

void nocturneThreadEntry(void *Context, n_handle /*Thread*/) {
  std::unique_ptr<ThreadTrampoline> Box(
      static_cast<ThreadTrampoline *>(Context));
  Box->Func(Box->Arg);
}

uint64_t queryThreadNumber(n_handle H) {
  if (!H)
    return 0;
  struct n_frame *Frame = nullptr;
  if (sys::nocturne::queryFrame(H, N_TEXT(N_THREAD_QUERY_INFO),
                                N_THREAD_INFO_SCHEMA,
                                sizeof(struct n_thread_info), &Frame) < 0)
    return 0;
  const auto *Info =
      static_cast<const struct n_thread_info *>(n_frame_payload(Frame));
  uint64_t Num = Info->number;
  n_free(Frame);
  return Num;
}

} // namespace

thread::native_handle_type
llvm_execute_on_thread_impl(thread::start_routine_type ThreadFunc, void *Arg,
                            std::optional<unsigned> StackSizeInBytes) {
  const struct n_startup_frame *Sf = n_process_startup();
  n_handle Job = Sf ? Sf->job : 0;
  auto *Box = new ThreadTrampoline{ThreadFunc, Arg};
  n_handle Handle = 0;
  n_result R = n_thread_create(Job, &nocturneThreadEntry, Box,
                               StackSizeInBytes.value_or(0), &Handle);
  if (R < 0) {
    delete Box;
    report_fatal_error("n_thread_create failed: " +
                       Twine(sys::nocturne::resultText(R)));
  }
  return static_cast<thread::native_handle_type>(Handle);
}

void llvm_thread_join_impl(thread::native_handle_type Thread) {
  if (!Thread)
    return;
  const struct n_startup_frame *Sf = n_process_startup();
  n_handle Job = Sf ? Sf->job : 0;
  n_handle Cq = 0;
  n_result R =
      n_object_create(N_TEXT(N_TYPE_COMPLETION_QUEUE), Job, nullptr, &Cq);
  if (R < 0)
    report_fatal_error("completion_queue create failed: " +
                       Twine(sys::nocturne::resultText(R)));
  R = n_handle_watch(Thread, N_THREAD_ENDED, Cq, 1);
  if (R >= 0) {
    struct n_completion Ev = {};
    n_cq_wait(Cq, &Ev, 1, 1, N_CLOCK_NEVER);
  }
  n_handle_close(Cq);
  n_handle_close(Thread);
}

void llvm_thread_detach_impl(thread::native_handle_type Thread) {
  if (Thread)
    n_handle_close(Thread);
}

thread::id llvm_thread_get_id_impl(thread::native_handle_type Thread) {
  return queryThreadNumber(Thread);
}

thread::id llvm_thread_get_current_id_impl() {
  thread_local uint64_t CachedId = 0;
  if (!CachedId)
    CachedId = queryThreadNumber(n_thread_self());
  return CachedId;
}

} // namespace llvm

uint64_t llvm::get_threadid() {
  return llvm::llvm_thread_get_current_id_impl();
}

uint32_t llvm::get_max_thread_name_length() { return 63; }

void llvm::set_thread_name(const Twine &Name) {
  SmallString<64> Storage;
  StringRef NameStr = Name.toStringRef(Storage);
  (void)n_handle_call(n_thread_self(), N_THREAD_NAME,
                      const_cast<char *>(NameStr.data()), NameStr.size());
}

void llvm::get_thread_name(SmallVectorImpl<char> &Name) {
  Name.clear();
  struct n_frame *Frame = nullptr;
  if (sys::nocturne::queryFrame(n_thread_self(), N_TEXT(N_THREAD_QUERY_INFO),
                                N_THREAD_INFO_SCHEMA,
                                sizeof(struct n_thread_info), &Frame) < 0)
    return;
  const auto *Info =
      static_cast<const struct n_thread_info *>(n_frame_payload(Frame));
  if (n_frame_slice_fits(Frame, Info->name, 1)) {
    n_text T = n_frame_text(Frame, Info->name);
    Name.append(reinterpret_cast<const char *>(T.utf8_ptr),
                reinterpret_cast<const char *>(T.utf8_ptr) + T.byte_len);
  }
  n_free(Frame);
}

llvm::SetThreadPriorityResult
llvm::set_thread_priority(ThreadPriority Priority) {
  struct n_schedule S = {};
  S.sched_class = N_SCHEDULE_FAIR;
  S.weight = N_SCHEDULE_WEIGHT_NORMAL;
  if (Priority == ThreadPriority::Low)
    S.weight = N_SCHEDULE_WEIGHT_NORMAL / 8;
  else if (Priority == ThreadPriority::Background)
    S.weight = 1;
  return n_handle_call(n_thread_self(), N_THREAD_SCHEDULE, &S, sizeof S) < 0
             ? SetThreadPriorityResult::FAILURE
             : SetThreadPriorityResult::SUCCESS;
}

static int computeHostNumHardwareThreads() {
  return static_cast<int>(n_parallel_helpers() + 1);
}

void llvm::ThreadPoolStrategy::apply_thread_strategy(
    unsigned ThreadPoolNum) const {
  (void)ThreadPoolNum;
}

llvm::BitVector llvm::get_thread_affinity_mask() { return {}; }

unsigned llvm::get_cpus() {
  return static_cast<unsigned>(n_parallel_helpers() + 1);
}

int llvm::get_physical_cores() { return computeHostNumHardwareThreads(); }
