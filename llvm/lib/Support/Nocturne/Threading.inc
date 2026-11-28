//===- Nocturne/Threading.inc - Nocturne Threading Impl. -------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Threads are Nocturne's native tasks: they share the process and are named by
// the id thread_create gives them. The scheduler places them on its CPUs;
// threads have no names, priorities or affinity to set.
//
//===----------------------------------------------------------------------===//

#include "llvm/ADT/BitVector.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/Twine.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/thread.h"
#include <nocturne.h>

namespace llvm {

thread::native_handle_type
llvm_execute_on_thread_impl(thread::start_routine_type ThreadFunc, void *Arg,
                            std::optional<unsigned> StackSizeInBytes) {
  n_result Thread =
      thread_create_sized(ThreadFunc, Arg, StackSizeInBytes.value_or(0));
  if (Thread < 0)
    report_fatal_error("thread_create failed: " + Twine(n_result_text(Thread)));
  return static_cast<thread::native_handle_type>(Thread);
}

void llvm_thread_join_impl(thread::native_handle_type Thread) {
  n_result R = thread_join(Thread);
  if (R < 0)
    report_fatal_error("thread_join failed: " + Twine(n_result_text(R)));
}

void llvm_thread_detach_impl(thread::native_handle_type Thread) {
  n_result R = thread_detach(Thread);
  if (R < 0)
    report_fatal_error("thread_detach failed: " + Twine(n_result_text(R)));
}

thread::id llvm_thread_get_id_impl(thread::native_handle_type Thread) {
  return Thread;
}

thread::id llvm_thread_get_current_id_impl() { return thread_id(); }

} // namespace llvm

uint64_t llvm::get_threadid() { return static_cast<uint64_t>(thread_id()); }

uint32_t llvm::get_max_thread_name_length() { return 0; }

void llvm::set_thread_name(const Twine &Name) {}

void llvm::get_thread_name(SmallVectorImpl<char> &Name) { Name.clear(); }

llvm::SetThreadPriorityResult
llvm::set_thread_priority(ThreadPriority Priority) {
  return SetThreadPriorityResult::FAILURE;
}

// The CPUs the scheduler runs threads on.
static int computeHostNumHardwareThreads() {
  struct kabi_cpuinfo Info = {};
  if (cpu_info(&Info) < 0 || Info.scheduler_cpus == 0)
    return 1;
  return static_cast<int>(Info.scheduler_cpus);
}

void llvm::ThreadPoolStrategy::apply_thread_strategy(
    unsigned ThreadPoolNum) const {}

llvm::BitVector llvm::get_thread_affinity_mask() { return {}; }

unsigned llvm::get_cpus() { return 1; }

// Nocturne does not tell cores from hardware threads.
int llvm::get_physical_cores() { return computeHostNumHardwareThreads(); }
