//===----------------------------------------------------------------------===////
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===////

#ifndef ATOMIC_SUPPORT_H
#define ATOMIC_SUPPORT_H

#include <__config>
#include <atomic>
#include <memory> // for __libcpp_relaxed_load

_LIBCPP_BEGIN_NAMESPACE_STD

namespace {

#if _LIBCPP_HAS_THREADS

// libc++ の中の、atomic で無い型の物への atomic な操作は atomic_ref（[atomics.ref.generic]）。
enum __libcpp_atomic_order {
  _AO_Relaxed = static_cast<int>(memory_order_relaxed),
  _AO_Consume = static_cast<int>(memory_order_consume),
  _AO_Acquire = static_cast<int>(memory_order_acquire),
  _AO_Release = static_cast<int>(memory_order_release),
  _AO_Acq_Rel = static_cast<int>(memory_order_acq_rel),
  _AO_Seq     = static_cast<int>(memory_order_seq_cst)
};

template <class _ValueType, class _FromType>
inline _LIBCPP_HIDE_FROM_ABI void __libcpp_atomic_store(_ValueType* __dest, _FromType __val, int __order = _AO_Seq) {
  atomic_ref<_ValueType>(*__dest).store(__val, static_cast<memory_order>(__order));
}

template <class _ValueType, class _FromType>
inline _LIBCPP_HIDE_FROM_ABI void __libcpp_relaxed_store(_ValueType* __dest, _FromType __val) {
  atomic_ref<_ValueType>(*__dest).store(__val, memory_order_relaxed);
}

// 読むだけで変えないので、const の外れた参照を atomic_ref に渡す。
template <class _ValueType>
inline _LIBCPP_HIDE_FROM_ABI _ValueType __libcpp_atomic_load(_ValueType const* __val, int __order = _AO_Seq) {
  return atomic_ref<_ValueType>(const_cast<_ValueType&>(*__val)).load(static_cast<memory_order>(__order));
}

template <class _ValueType, class _AddType>
inline _LIBCPP_HIDE_FROM_ABI _ValueType __libcpp_atomic_add(_ValueType* __val, _AddType __a, int __order = _AO_Seq) {
  return atomic_ref<_ValueType>(*__val).fetch_add(__a, static_cast<memory_order>(__order)) + __a;
}

template <class _ValueType>
inline _LIBCPP_HIDE_FROM_ABI _ValueType
__libcpp_atomic_exchange(_ValueType* __target, _ValueType __value, int __order = _AO_Seq) {
  return atomic_ref<_ValueType>(*__target).exchange(__value, static_cast<memory_order>(__order));
}

template <class _ValueType>
inline _LIBCPP_HIDE_FROM_ABI bool __libcpp_atomic_compare_exchange(
    _ValueType* __val,
    _ValueType* __expected,
    _ValueType __after,
    int __success_order = _AO_Seq,
    int __fail_order    = _AO_Seq) {
  return atomic_ref<_ValueType>(*__val).compare_exchange_weak(
      *__expected, __after, static_cast<memory_order>(__success_order), static_cast<memory_order>(__fail_order));
}

#else // _LIBCPP_HAS_THREADS

enum __libcpp_atomic_order { _AO_Relaxed, _AO_Consume, _AO_Acquire, _AO_Release, _AO_Acq_Rel, _AO_Seq };

template <class _ValueType, class _FromType>
inline _LIBCPP_HIDE_FROM_ABI void __libcpp_atomic_store(_ValueType* __dest, _FromType __val, int = 0) {
  *__dest = __val;
}

template <class _ValueType, class _FromType>
inline _LIBCPP_HIDE_FROM_ABI void __libcpp_relaxed_store(_ValueType* __dest, _FromType __val) {
  *__dest = __val;
}

template <class _ValueType>
inline _LIBCPP_HIDE_FROM_ABI _ValueType __libcpp_atomic_load(_ValueType const* __val, int = 0) {
  return *__val;
}

template <class _ValueType, class _AddType>
inline _LIBCPP_HIDE_FROM_ABI _ValueType __libcpp_atomic_add(_ValueType* __val, _AddType __a, int = 0) {
  return *__val += __a;
}

template <class _ValueType>
inline _LIBCPP_HIDE_FROM_ABI _ValueType
__libcpp_atomic_exchange(_ValueType* __target, _ValueType __value, int = _AO_Seq) {
  _ValueType old = *__target;
  *__target      = __value;
  return old;
}

template <class _ValueType>
inline _LIBCPP_HIDE_FROM_ABI bool
__libcpp_atomic_compare_exchange(_ValueType* __val, _ValueType* __expected, _ValueType __after, int = 0, int = 0) {
  if (*__val == *__expected) {
    *__val = __after;
    return true;
  }
  *__expected = *__val;
  return false;
}

#endif // _LIBCPP_HAS_THREADS

} // namespace

_LIBCPP_END_NAMESPACE_STD

#endif // ATOMIC_SUPPORT_H
