//===----------------------------------------------------------------------===//
//
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// C++ のランタイムの関数（docs/nocturne-cxx-abi.md の 6.1、7 章）：例外のオブジェクトと投げと捕捉、std::exception_ptr の
// 下回り、std::terminate、静的な局所の変数のゲート。例外は core.NLIB の n_unwind_raise が運ぶ
// （docs/nocturne-native-abi.md の §0「例外の受け渡し」）。

#include "nocturne_cxx_runtime.h"

#include <nocturne/core/alloc.h>
#include <nocturne/core/handle.h>
#include <nocturne/core/process.h>
#include <nocturne/core/queue.h>
#include <nocturne/core/time.h>

#include <atomic>
#include <cstddef>
#include <exception>
#include <new>
#include <typeinfo>
#include <tsuki/frame.h>
#include <tsuki/hint.h>

namespace nocturne_cxx {
namespace {

// 捕まえている例外の連なりの項。C++ の例外では投げの記録に埋め、ほかのランタイムの例外では捕まえた時に確保する。
struct handling {
  handling *next;
  int64_t handlers; // この例外を捕まえている節の数。投げ直して飛んでいる間は負
  n_unwind_exception *exception;
};

// 投げ一回の記録。throw の投げは例外の頭に埋め、std::rethrow_exception の投げは確保する（同じオブジェクトを、写さずに
// 幾つものスレッドが同時に投げられる）。
struct raise {
  handling node;
  void *object;   // 例外のオブジェクト
  void *adjusted; // n_exc_match が決めた、捕まえる側に渡す値
  n_unwind_exception unwind;
};

// 例外の頭（7.1）。オブジェクトの直前に置き、関数ポインターを持たない：オブジェクトを壊す関数は型の記録の destroy_rel から
// 引き、ほかのランタイムが捕まえた例外を捨てる関数は LANGUAGES の項である。
struct header {
  uint64_t lead;       // 確保した塊の先頭からオブジェクトまでの byte 数
  uint64_t references; // 生きている投げと std::exception_ptr の数
  const n_cxx_type *type;
  raise thrown; // throw の投げ
};

static_assert(sizeof(header) % alignof(header) == 0);

struct thread_state {
  handling *caught;  // 捕まえている例外（内側が先）
  uint64_t uncaught; // 投げてまだ捕まえていない C++ の例外の数
  bool terminating;  // std::terminate の中
};

constinit thread_local thread_state state{};

header *header_of(void *object) noexcept { return static_cast<header *>(object) - 1; }

raise *raise_of(n_unwind_exception *ex) noexcept {
  return reinterpret_cast<raise *>(reinterpret_cast<uint8_t *>(ex) - offsetof(raise, unwind));
}

bool native(const n_unwind_exception *ex) noexcept { return ex->language == N_CXX_EXCEPTION_LANGUAGE; }

void start(raise *r, void *object) noexcept {
  r->node = {nullptr, 0, &r->unwind};
  r->object = object;
  r->adjusted = object;
  r->unwind = {N_CXX_EXCEPTION_LANGUAGE, 0};
}

// 投げる。捕まえるフレームが無ければ（7.2 の noexcept を含む）n_unwind_raise が投げた所のスタックのまま戻るので、
// std::terminate のハンドラーが std::current_exception で例外を読めるよう、捕まえた形にしてから止める。
[[noreturn]] void fly(n_unwind_exception *ex) {
  n_unwind_raise(ex);
  n_exc_enter(ex, N_EXC_ENTER_CATCH);
  std::terminate();
}

// 投げの記録を使い終える：確保した記録なら返し、オブジェクトへの参照を一つ外す。
void finish(raise *r) noexcept {
  void *object = r->object;
  if (r != &header_of(object)->thrown)
    n_free(r);
  n_exc_dec_ref(object);
}

void *allocate(uint64_t bytes, uint64_t align) noexcept {
  void *block;
  if (n_alloc(bytes, align, &block) < 0)
    std::terminate(); // 例外の記録を置けない
  return block;
}

[[noreturn]] void default_terminate() noexcept { halt(tsuki_return_address(0)); }

constinit std::atomic<std::terminate_handler> terminate_function{default_terminate};
constinit std::atomic<std::new_handler> new_function{nullptr};

[[noreturn]] void panic(uint64_t reason, const void *from) {
  switch (reason) {
  case N_CXX_PANIC_TERMINATE:
    std::terminate();
  case N_CXX_PANIC_BAD_CAST:
    throw std::bad_cast();
  case N_CXX_PANIC_BAD_TYPEID:
    throw std::bad_typeid();
  case N_CXX_PANIC_BAD_ARRAY_LEN:
    throw std::bad_array_new_length();
  default: // 純粋仮想と削除した仮想の呼び出し、知らない理由
    halt(from);
  }
}

constexpr uint64_t gate_idle = 0, gate_done = 1, gate_running = 2, gate_waited = 3;

} // namespace

[[noreturn]] void halt(const void *from) noexcept {
  n_handle_call(n_process_startup()->process, N_PROCESS_ABORT, const_cast<void *>(from), 0);
  tsuki_trap(); // 打ち切りは戻らない
}

} // namespace nocturne_cxx

using namespace nocturne_cxx;

namespace std {

terminate_handler set_terminate(terminate_handler handler) noexcept {
  return terminate_function.exchange(handler != nullptr ? handler : default_terminate, memory_order_acq_rel);
}

terminate_handler get_terminate() noexcept { return terminate_function.load(memory_order_acquire); }

[[noreturn]] void terminate() noexcept {
  // ハンドラーが投げると、noexcept のこの関数でまた std::terminate に来る。
  if (state.terminating)
    halt(tsuki_return_address(0));
  state.terminating = true;
  get_terminate()();
  halt(tsuki_return_address(0)); // ハンドラーは戻ってはならない（[terminate.handler]）
}

new_handler set_new_handler(new_handler handler) noexcept { return new_function.exchange(handler, memory_order_acq_rel); }

new_handler get_new_handler() noexcept { return new_function.load(memory_order_acquire); }

} // namespace std

extern "C" {

N_CXX_ABI_API void *n_exc_prepare(uint64_t payload_bytes, uint64_t payload_align, const n_cxx_type *type) {
  const uint64_t align = payload_align > alignof(header) ? payload_align : alignof(header);
  const uint64_t lead = (sizeof(header) + align - 1) & ~(align - 1);
  if (payload_bytes > UINT64_MAX - lead)
    std::terminate();
  void *object = static_cast<uint8_t *>(allocate(lead + payload_bytes, align)) + lead;
  header *h = header_of(object);
  h->lead = lead;
  h->references = 0;
  h->type = type;
  start(&h->thrown, object);
  return object;
}

N_CXX_ABI_API void n_exc_discard(void *payload) { n_free(static_cast<uint8_t *>(payload) - header_of(payload)->lead); }

N_CXX_ABI_API [[noreturn]] void n_exc_raise(void *payload) {
  if (payload != nullptr) {
    header_of(payload)->references = 1;
    ++state.uncaught;
    fly(&header_of(payload)->thrown.unwind);
  }
  // throw;（[expr.throw] の 3）
  handling *top = state.caught;
  if (top == nullptr)
    std::terminate();
  if (top->handlers > 0)
    top->handlers = -top->handlers;
  if (native(top->exception)) {
    raise *r = raise_of(top->exception);
    r->adjusted = r->object;
    ++state.uncaught;
  }
  fly(top->exception);
}

N_CXX_ABI_API void *n_exc_enter(n_unwind_exception *ex, uint64_t mode) {
  const bool ours = native(ex);
  if (mode == N_EXC_ENTER_PEEK)
    return ours ? raise_of(ex)->adjusted : nullptr;
  handling *node;
  if (ours) {
    node = &raise_of(ex)->node;
  } else if (state.caught != nullptr && state.caught->exception == ex) {
    node = state.caught;
  } else {
    node = static_cast<handling *>(allocate(sizeof(handling), alignof(handling)));
    *node = {nullptr, 0, ex};
  }
  node->handlers = node->handlers < 0 ? 1 - node->handlers : node->handlers + 1;
  if (node != state.caught) {
    node->next = state.caught;
    state.caught = node;
  }
  if (!ours)
    return nullptr;
  if (state.uncaught > 0)
    --state.uncaught;
  return raise_of(ex)->adjusted;
}

N_CXX_ABI_API void n_exc_leave(void) {
  handling *node = state.caught;
  if (node == nullptr) // 捕まえていないのに節を終えた
    halt(tsuki_return_address(0));
  const bool flying = node->handlers < 0;
  node->handlers += flying ? 1 : -1;
  if (node->handlers != 0)
    return;
  state.caught = node->next;
  node->next = nullptr;
  n_unwind_exception *ex = node->exception;
  if (native(ex)) {
    if (!flying)
      finish(raise_of(ex));
    return;
  }
  n_free(node);
  if (!flying)
    n_unwind_discard(ex);
}

N_CXX_ABI_API uint64_t n_exc_match(n_unwind_exception *ex, const void *catch_type) {
  if (!native(ex))
    return 0;
  raise *r = raise_of(ex);
  void *adjusted = r->object;
  if (!converts(header_of(r->object)->type, static_cast<const n_cxx_type *>(catch_type), &adjusted))
    return 0;
  r->adjusted = adjusted;
  return 1;
}

N_CXX_ABI_API void n_exc_drop(n_unwind_exception *ex) { finish(raise_of(ex)); }

N_CXX_ABI_API [[noreturn]] void n_cxx_panic(uint64_t reason) { panic(reason, tsuki_return_address(0)); }

N_CXX_ABI_API [[noreturn]] void n_cxx_panic_terminate(void) {
  panic(N_CXX_PANIC_TERMINATE, tsuki_return_address(0));
}

N_CXX_ABI_API [[noreturn]] void n_cxx_panic_pure_virtual(void) {
  panic(N_CXX_PANIC_PURE_VIRTUAL, tsuki_return_address(0));
}

N_CXX_ABI_API [[noreturn]] void n_cxx_panic_deleted_virtual(void) {
  panic(N_CXX_PANIC_DELETED_VIRTUAL, tsuki_return_address(0));
}

N_CXX_ABI_API uint64_t n_once_enter(uint64_t *gate) {
  std::atomic_ref<uint64_t> word(*gate);
  for (;;) {
    uint64_t now = word.load(std::memory_order_acquire);
    if (now == gate_done)
      return 0;
    if (now == gate_idle) {
      if (word.compare_exchange_weak(now, gate_running, std::memory_order_acquire, std::memory_order_acquire))
        return 1;
      continue;
    }
    if (now == gate_running &&
        !word.compare_exchange_weak(now, gate_waited, std::memory_order_relaxed, std::memory_order_relaxed))
      continue;
    n_wait_on_address(gate, gate_waited, N_CLOCK_NEVER);
  }
}

N_CXX_ABI_API void n_once_leave(uint64_t *gate, uint64_t succeeded) {
  std::atomic_ref<uint64_t> word(*gate);
  if (word.exchange(succeeded != 0 ? gate_done : gate_idle, std::memory_order_release) == gate_waited)
    n_wake_address(gate, UINT64_MAX);
}

void n_exc_inc_ref(void *payload) {
  if (payload != nullptr)
    std::atomic_ref<uint64_t>(header_of(payload)->references).fetch_add(1, std::memory_order_relaxed);
}

void n_exc_dec_ref(void *payload) {
  if (payload == nullptr)
    return;
  header *h = header_of(payload);
  if (std::atomic_ref<uint64_t>(h->references).fetch_sub(1, std::memory_order_acq_rel) != 1)
    return;
  if (h->type->kind == N_CXX_TYPE_RECORD) {
    const auto *record = reinterpret_cast<const n_cxx_record_type *>(h->type);
    if (record->destroy_rel != 0)
      reinterpret_cast<void (*)(void *)>(reinterpret_cast<uintptr_t>(record) + record->destroy_rel)(payload);
  }
  n_exc_discard(payload);
}

void *n_exc_current_primary(void) {
  handling *top = state.caught;
  if (top == nullptr || !native(top->exception))
    return nullptr;
  void *object = raise_of(top->exception)->object;
  n_exc_inc_ref(object);
  return object;
}

[[noreturn]] void n_exc_rethrow_primary(void *payload) {
  if (payload == nullptr)
    std::terminate();
  auto *r = static_cast<raise *>(allocate(sizeof(raise), alignof(raise)));
  start(r, payload);
  n_exc_inc_ref(payload);
  ++state.uncaught;
  fly(&r->unwind);
}

uint64_t n_exc_uncaught_count(void) { return state.uncaught; }

} // extern "C"

namespace nocturne_cxx {

// LANGUAGES の項（docs/nos.md の 3.8）：C++ の例外の印と、ほかのランタイムが捕まえた C++ の例外を捨てる関数。表の塊は
// 参照されないので、外の結び付きで残す。
struct language {
  uint64_t mark;
  void (*discard)(n_unwind_exception *);
};

[[nocturne::table("languages")]] extern constinit const language language_entry{N_CXX_EXCEPTION_LANGUAGE, n_exc_drop};

} // namespace nocturne_cxx
