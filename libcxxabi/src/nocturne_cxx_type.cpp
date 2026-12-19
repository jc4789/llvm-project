//===----------------------------------------------------------------------===//
//
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// 型の記録をたどる照合：dynamic_cast（n_cxx_cast）と、例外を捕まえる型への変換（docs/nocturne-cxx-abi.md の 4 章、7 章）。
// 型の同一性は型の記録の番地で決め、名前を比べない（4.1）。

#include "nocturne_cxx_runtime.h"

#include <nocturne/core/alloc.h>

#include <cstddef>
#include <typeinfo>
#include <tsuki/frame.h>

namespace nocturne_cxx {
namespace {

constexpr uint64_t qualifiers = N_CXX_TYPE_CONST | N_CXX_TYPE_VOLATILE | N_CXX_TYPE_RESTRICT;

// 基本の型の記録は cxx.NLIB が持ち、ほかのイメージはインポートするので、番地で比べられる。
const n_cxx_type *void_type() noexcept { return reinterpret_cast<const n_cxx_type *>(&typeid(void)); }
const n_cxx_type *null_type() noexcept { return reinterpret_cast<const n_cxx_type *>(&typeid(std::nullptr_t)); }

// 部分オブジェクトの場所。オブジェクトがある時は root が nullptr で、at が番地。無い時（空のポインターを捕まえる照合）は、
// at が root の先頭からの byte 数で、root は位置を数え始めた仮想基底の型（最派生のオブジェクトなら nullptr）。仮想基底の
// 部分オブジェクトは最派生のオブジェクトの中で型ごとに一つなので、どちらの形でも、同じ型の違う部分オブジェクトは違う場所になる。
struct place {
  const n_cxx_type *root;
  intptr_t at;
  bool operator==(const place &) const = default;
};

// 部分オブジェクトから、探す部分オブジェクトへ届くか。
struct reach {
  bool any;  // どれかの道で届く
  bool open; // 公開の基底だけを通る道で届く
};

// 訪れた仮想基底の印（4.2：同じ基底を二度たどらない）。鍵は仮想基底の型の記録の番地。開いた番地の表で、半分を超える前に倍に
// する。確保できなければ印を付けずに進む：たどり直すだけで、答えは変わらない。
class marks {
public:
  struct mark {
    const n_cxx_type *type;
    bool open; // 公開の道で訪れた
    reach result;
  };

  marks() = default;
  marks(const marks &) = delete;
  marks &operator=(const marks &) = delete;
  ~marks() { n_free(slots_); }

  const mark *find(const n_cxx_type *type) const noexcept {
    if (slots_ == nullptr)
      return nullptr;
    for (uint64_t i = slot_of(type);; i = (i + 1) & mask()) {
      if (slots_[i].type == type)
        return &slots_[i];
      if (slots_[i].type == nullptr)
        return nullptr;
    }
  }

  void put(const n_cxx_type *type, bool open, reach result) noexcept {
    if (mark *m = const_cast<mark *>(find(type))) {
      m->open |= open;
      return;
    }
    if ((count_ + 1) * 2 > capacity() && !grow())
      return;
    insert({type, open, result});
  }

private:
  uint64_t capacity() const noexcept { return slots_ == nullptr ? 0 : uint64_t{1} << bits_; }
  uint64_t mask() const noexcept { return capacity() - 1; }

  // 黄金比の掛け算の散らし（Knuth, TAOCP 第 3 巻 6.4）：掛ける数は 2^64 / φ。
  uint64_t slot_of(const n_cxx_type *type) const noexcept {
    return (reinterpret_cast<uintptr_t>(type) * 0x9E3779B97F4A7C15ull) >> (64 - bits_);
  }

  void insert(const mark &m) noexcept {
    uint64_t i = slot_of(m.type);
    while (slots_[i].type != nullptr)
      i = (i + 1) & mask();
    slots_[i] = m;
    ++count_;
  }

  bool grow() noexcept {
    const uint64_t bits = slots_ == nullptr ? 1 : bits_ + 1;
    void *block;
    if (n_alloc(sizeof(mark) << bits, alignof(mark), &block) < 0)
      return false;
    mark *old = slots_;
    const uint64_t old_capacity = capacity();
    slots_ = static_cast<mark *>(block);
    bits_ = bits;
    count_ = 0;
    for (uint64_t i = 0; i < capacity(); ++i)
      slots_[i].type = nullptr;
    for (uint64_t i = 0; i < old_capacity; ++i)
      if (old[i].type != nullptr)
        insert(old[i]);
    n_free(old);
    return true;
  }

  mark *slots_ = nullptr;
  uint64_t bits_ = 0;
  uint64_t count_ = 0;
};

// 最派生のオブジェクト（か、例外のオブジェクトとポインターの先の型）から、基底の部分オブジェクトを一度ずつたどり、型 dst の
// 部分オブジェクトの数と道の公開を数える。seek を与えると、探す部分オブジェクト v について、上から公開の道で届くかと、v を
// 含む dst の部分オブジェクトも数える。
class walk {
public:
  walk(const n_cxx_type *dst, bool have_object) noexcept : dst_(dst), have_object_(have_object) {}

  void seek(const n_cxx_type *src, place v) noexcept {
    src_ = src;
    v_ = v;
  }

  // dst の部分オブジェクトがこの場所にあれば、v を公開で含む一つだけの dst で、そこで終える（known_offset が 0 以上）。
  void stop_at(place hint) noexcept {
    hint_ = hint;
    has_hint_ = true;
  }

  reach visit(const n_cxx_type *type, place p, bool open) noexcept {
    if (type == dst_ && has_hint_ && p == hint_) {
      down_found = true;
      down_ambiguous = false;
      down_place = p;
      down_open = true;
      done_ = true;
      return {true, true};
    }
    reach r{false, false};
    if (src_ != nullptr && type == src_ && p == v_) {
      r = {true, true};
      src_open |= open;
    }
    if (type->kind == N_CXX_TYPE_RECORD) {
      const auto *record = reinterpret_cast<const n_cxx_record_type *>(type);
      const auto *bases = reinterpret_cast<const n_cxx_base_entry *>(reinterpret_cast<const uint8_t *>(record) +
                                                                     record->bases_rel);
      for (uint64_t i = 0; i < record->base_count && !done_; ++i) {
        const n_cxx_base_entry &base = bases[i];
        const n_cxx_type *base_type = type_at(&base, base.type_rel);
        const bool edge = (base.flags & N_CXX_BASE_PUBLIC) != 0;
        const reach child = (base.flags & N_CXX_BASE_VIRTUAL) != 0
                                ? visit_virtual(base_type, p, base.location, open && edge)
                                : visit(base_type, {p.root, p.at + base.location}, open && edge);
        r.any |= child.any;
        r.open |= child.open && edge;
      }
    }
    if (type == dst_ && !done_)
      note(p, open, r);
    return r;
  }

  bool dst_found = false, dst_ambiguous = false, dst_open = false;
  place dst_place{};
  bool down_found = false, down_ambiguous = false, down_open = false;
  place down_place{};
  bool src_open = false;

private:
  reach visit_virtual(const n_cxx_type *type, place p, int64_t location, bool open) noexcept {
    // 公開の道で訪れたか、今の道も公開でなければ、たどり直さない。公開でない道だけで訪れた基底へ公開の道で来た時は、
    // 公開を下へ伝えるために一度だけたどり直す。
    if (const marks::mark *m = marks_.find(type); m != nullptr && (m->open || !open))
      return m->result;
    place q{type, 0};
    if (have_object_) {
      // 仮想基底までの byte 数は、この部分オブジェクトの vptr からの負の位置にある（3.2）。
      const auto *vptr = *reinterpret_cast<const uint8_t *const *>(p.at);
      q = {nullptr, p.at + *reinterpret_cast<const int64_t *>(vptr + location)};
    }
    const reach r = visit(type, q, open);
    marks_.put(type, open, r);
    return r;
  }

  void note(place p, bool open, reach r) noexcept {
    if (!dst_found) {
      dst_found = true;
      dst_place = p;
      dst_open = open;
    } else if (dst_place == p) {
      dst_open |= open;
    } else {
      dst_ambiguous = true;
    }
    if (!r.any)
      return;
    if (!down_found) {
      down_found = true;
      down_place = p;
      down_open = r.open;
    } else if (!(down_place == p)) {
      down_ambiguous = true;
    }
  }

  const n_cxx_type *dst_;
  bool have_object_;
  const n_cxx_type *src_ = nullptr;
  place v_{};
  place hint_{};
  bool has_hint_ = false;
  bool done_ = false;
  marks marks_;
};

// derived の object（NULL なら、オブジェクトの無い型だけの照合）から、一つだけの公開の基底 base を探す。
bool find_base(const n_cxx_type *derived, void *object, const n_cxx_type *base, void **out) noexcept {
  const bool have_object = object != nullptr;
  walk w(base, have_object);
  w.visit(derived, {nullptr, reinterpret_cast<intptr_t>(object)}, true);
  if (!w.dst_found || w.dst_ambiguous || !w.dst_open)
    return false;
  *out = have_object ? reinterpret_cast<void *>(w.dst_place.at) : nullptr;
  return true;
}

// 一番外の段の変換：cv を外さず、noexcept を足さない（関数へのポインターの変換は noexcept を外せる）。
bool top_qualifies(const n_cxx_type *thrown, const n_cxx_type *handler) noexcept {
  return (thrown->flags & ~handler->flags & qualifiers) == 0 &&
         (handler->flags & ~thrown->flags & N_CXX_TYPE_NOEXCEPT) == 0;
}

// 内側の段の資格の変換（[conv.qual]）。先の型が違う段より外の全部の段に const が要り、内側では noexcept を変えられない。
bool nested_qualifies(const n_cxx_type *outer, const n_cxx_type *to, const n_cxx_type *from) noexcept {
  if ((outer->flags & N_CXX_TYPE_CONST) == 0 || to->kind != from->kind)
    return false;
  if (to->kind != N_CXX_TYPE_POINTER && to->kind != N_CXX_TYPE_MEMBER_PTR)
    return false;
  if ((from->flags & ~to->flags & qualifiers) != 0 || ((from->flags ^ to->flags) & N_CXX_TYPE_NOEXCEPT) != 0)
    return false;
  if (to->kind == N_CXX_TYPE_MEMBER_PTR && member_record(to) != member_record(from))
    return false;
  const n_cxx_type *a = pointee(to);
  const n_cxx_type *b = pointee(from);
  return a == b || nested_qualifies(to, a, b);
}

bool converts_pointer(const n_cxx_type *thrown, const n_cxx_type *handler, void **adjusted) noexcept {
  if (thrown == null_type()) {
    *adjusted = nullptr;
    return true;
  }
  if (thrown->kind != N_CXX_TYPE_POINTER)
    return false;
  void *value = *static_cast<void *const *>(*adjusted);
  if (thrown != handler) {
    if (!top_qualifies(thrown, handler))
      return false;
    const n_cxx_type *to = pointee(handler);
    const n_cxx_type *from = pointee(thrown);
    if (to == from) {
    } else if (to == void_type()) {
      if (from->kind == N_CXX_TYPE_FUNCTION)
        return false;
    } else if (to->kind == N_CXX_TYPE_RECORD && from->kind == N_CXX_TYPE_RECORD) {
      if (!find_base(from, value, to, &value))
        return false;
    } else if (!nested_qualifies(handler, to, from)) {
      return false;
    }
  }
  *adjusted = value;
  return true;
}

bool converts_member(const n_cxx_type *thrown, const n_cxx_type *handler, void **adjusted) noexcept {
  if (thrown == null_type()) {
    // 捕まえる側は、メンバーへのポインターを値の番地から読む。空の値の形は 2 章。
    static constexpr n_cxx_member_fn_ptr null_function{0, 0, 0};
    static constexpr int64_t null_data = N_CXX_MEMBER_DATA_NULL;
    *adjusted = pointee(handler)->kind == N_CXX_TYPE_FUNCTION ? const_cast<n_cxx_member_fn_ptr *>(&null_function)
                                                              : static_cast<void *>(const_cast<int64_t *>(&null_data));
    return true;
  }
  if (thrown == handler)
    return true;
  if (thrown->kind != N_CXX_TYPE_MEMBER_PTR || member_record(thrown) != member_record(handler) ||
      !top_qualifies(thrown, handler))
    return false;
  const n_cxx_type *to = pointee(handler);
  const n_cxx_type *from = pointee(thrown);
  return to == from || nested_qualifies(handler, to, from);
}

bool converts_record(const n_cxx_type *thrown, const n_cxx_type *handler, void **adjusted) noexcept {
  if (thrown == handler)
    return true;
  return thrown->kind == N_CXX_TYPE_RECORD && find_base(thrown, *adjusted, handler, adjusted);
}

} // namespace

bool converts(const n_cxx_type *thrown, const n_cxx_type *handler, void **adjusted) noexcept {
  switch (handler->kind) {
  case N_CXX_TYPE_POINTER:
    return converts_pointer(thrown, handler, adjusted);
  case N_CXX_TYPE_MEMBER_PTR:
    return converts_member(thrown, handler, adjusted);
  case N_CXX_TYPE_RECORD:
    return converts_record(thrown, handler, adjusted);
  default:
    return thrown == handler;
  }
}

} // namespace nocturne_cxx

// [expr.dynamic.cast] の 8：v を公開で含む一つだけの dst（下へ）か、v が最派生のオブジェクトの公開の基底で、最派生の
// オブジェクトが一つだけの公開の基底 dst を持つ時のそれ（横へ）。obj は空でない。
extern "C" N_CXX_ABI_API void *n_cxx_cast(const void *obj, const n_cxx_type *src, const n_cxx_type *dst,
                                          int64_t known_offset) {
  using namespace nocturne_cxx;
  const auto *vptr = *static_cast<const uint8_t *const *>(obj);
  const int64_t type_rel = *reinterpret_cast<const int64_t *>(vptr + N_CXX_VTABLE_TYPE_REL);
  if (type_rel == 0) // 動的な型のクラスが --rtti=no で組まれ、型の記録が無い
    halt(tsuki_return_address(0));
  const n_cxx_type *whole_type = type_at(vptr, type_rel);
  const intptr_t at = reinterpret_cast<intptr_t>(obj);
  const intptr_t whole = at + *reinterpret_cast<const int64_t *>(vptr + N_CXX_VTABLE_OFFSET_TO_TOP);

  // 最派生の型が dst なら、dst の部分オブジェクトは最派生のオブジェクトだけで、横へのキャストは無い。
  if (whole_type == dst) {
    if (known_offset == N_CXX_CAST_NOT_PUBLIC_BASE)
      return nullptr;
    if (known_offset >= 0)
      return whole + known_offset == at ? reinterpret_cast<void *>(whole) : nullptr;
  }

  walk w(dst, true);
  w.seek(src, {nullptr, at});
  if (known_offset >= 0)
    w.stop_at({nullptr, at - known_offset});
  w.visit(whole_type, {nullptr, whole}, true);
  if (known_offset != N_CXX_CAST_NOT_PUBLIC_BASE && w.down_found && !w.down_ambiguous && w.down_open)
    return reinterpret_cast<void *>(w.down_place.at);
  if (w.src_open && w.dst_found && !w.dst_ambiguous && w.dst_open)
    return reinterpret_cast<void *>(w.dst_place.at);
  return nullptr;
}
