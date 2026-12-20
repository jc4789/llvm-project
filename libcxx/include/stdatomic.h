// -*- C++ -*-
//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef _LIBCPP_STDATOMIC_H
#define _LIBCPP_STDATOMIC_H

/*
    stdatomic.h synopsis

template<class T>
  using std-atomic = std::atomic<T>;        // exposition only

#define _Atomic(T) std-atomic<T>

#define ATOMIC_BOOL_LOCK_FREE see below
#define ATOMIC_CHAR_LOCK_FREE see below
#define ATOMIC_CHAR16_T_LOCK_FREE see below
#define ATOMIC_CHAR32_T_LOCK_FREE see below
#define ATOMIC_WCHAR_T_LOCK_FREE see below
#define ATOMIC_SHORT_LOCK_FREE see below
#define ATOMIC_INT_LOCK_FREE see below
#define ATOMIC_LONG_LOCK_FREE see below
#define ATOMIC_LLONG_LOCK_FREE see below
#define ATOMIC_POINTER_LOCK_FREE see below

using std::memory_order                // see below
using std::memory_order_relaxed        // see below
using std::memory_order_consume        // see below
using std::memory_order_acquire        // see below
using std::memory_order_release        // see below
using std::memory_order_acq_rel        // see below
using std::memory_order_seq_cst        // see below

using std::atomic_flag                 // see below

using std::atomic_bool                 // see below
using std::atomic_char                 // see below
using std::atomic_schar                // see below
using std::atomic_uchar                // see below
using std::atomic_short                // see below
using std::atomic_ushort               // see below
using std::atomic_int                  // see below
using std::atomic_uint                 // see below
using std::atomic_long                 // see below
using std::atomic_ulong                // see below
using std::atomic_llong                // see below
using std::atomic_ullong               // see below
using std::atomic_char8_t              // see below
using std::atomic_char16_t             // see below
using std::atomic_char32_t             // see below
using std::atomic_wchar_t              // see below
using std::atomic_int8_t               // see below
using std::atomic_uint8_t              // see below
using std::atomic_int16_t              // see below
using std::atomic_uint16_t             // see below
using std::atomic_int32_t              // see below
using std::atomic_uint32_t             // see below
using std::atomic_int64_t              // see below
using std::atomic_uint64_t             // see below
using std::atomic_int_least8_t         // see below
using std::atomic_uint_least8_t        // see below
using std::atomic_int_least16_t        // see below
using std::atomic_uint_least16_t       // see below
using std::atomic_int_least32_t        // see below
using std::atomic_uint_least32_t       // see below
using std::atomic_int_least64_t        // see below
using std::atomic_uint_least64_t       // see below
using std::atomic_int_fast8_t          // see below
using std::atomic_uint_fast8_t         // see below
using std::atomic_int_fast16_t         // see below
using std::atomic_uint_fast16_t        // see below
using std::atomic_int_fast32_t         // see below
using std::atomic_uint_fast32_t        // see below
using std::atomic_int_fast64_t         // see below
using std::atomic_uint_fast64_t        // see below
using std::atomic_intptr_t             // see below
using std::atomic_uintptr_t            // see below
using std::atomic_size_t               // see below
using std::atomic_ptrdiff_t            // see below
using std::atomic_intmax_t             // see below
using std::atomic_uintmax_t            // see below

using std::atomic_is_lock_free                         // see below
using std::atomic_load                                 // see below
using std::atomic_load_explicit                        // see below
using std::atomic_store                                // see below
using std::atomic_store_explicit                       // see below
using std::atomic_exchange                             // see below
using std::atomic_exchange_explicit                    // see below
using std::atomic_compare_exchange_strong              // see below
using std::atomic_compare_exchange_strong_explicit     // see below
using std::atomic_compare_exchange_weak                // see below
using std::atomic_compare_exchange_weak_explicit       // see below
using std::atomic_fetch_add                            // see below
using std::atomic_fetch_add_explicit                   // see below
using std::atomic_fetch_sub                            // see below
using std::atomic_fetch_sub_explicit                   // see below
using std::atomic_fetch_or                             // see below
using std::atomic_fetch_or_explicit                    // see below
using std::atomic_fetch_xor                            // see below
using std::atomic_fetch_xor_explicit                   // see below
using std::atomic_fetch_and                            // see below
using std::atomic_fetch_and_explicit                   // see below
using std::atomic_flag_test_and_set                    // see below
using std::atomic_flag_test_and_set_explicit           // see below
using std::atomic_flag_clear                           // see below
using std::atomic_flag_clear_explicit                  // see below

using std::atomic_thread_fence                         // see below
using std::atomic_signal_fence                         // see below

*/

#if defined(__cplusplus) && __cplusplus < 201103L && defined(_LIBCPP_USE_FROZEN_CXX03_HEADERS)
#  include <__cxx03/stdatomic.h>
#else
#  include <__config>

#  if !defined(_LIBCPP_HAS_NO_PRAGMA_SYSTEM_HEADER)
#    pragma GCC system_header
#  endif

#  if defined(__cplusplus) && _LIBCPP_STD_VER >= 23

#    if defined(__nocturne__)
// A C header that Nocturne's C and C++ share can include this one inside
// extern "C": templates and the names of std have C++ linkage ([temp.pre]).
extern "C++" {
#    endif

#    include <atomic>
#    include <version>
#    if defined(__nocturne__)
#      include <__bit/has_single_bit.h>
#      include <__type_traits/is_const.h>
#      include <__type_traits/is_trivially_copyable.h>
#      include <__type_traits/remove_cv.h>
#      include <__type_traits/type_identity.h>
#    endif

#    ifdef _Atomic
#      undef _Atomic
#    endif

#    define _Atomic(_Tp) ::std::atomic<_Tp>

using std::memory_order _LIBCPP_USING_IF_EXISTS;
using std::memory_order_relaxed _LIBCPP_USING_IF_EXISTS;
using std::memory_order_consume _LIBCPP_USING_IF_EXISTS;
using std::memory_order_acquire _LIBCPP_USING_IF_EXISTS;
using std::memory_order_release _LIBCPP_USING_IF_EXISTS;
using std::memory_order_acq_rel _LIBCPP_USING_IF_EXISTS;
using std::memory_order_seq_cst _LIBCPP_USING_IF_EXISTS;

using std::atomic_flag _LIBCPP_USING_IF_EXISTS;

using std::atomic_bool _LIBCPP_USING_IF_EXISTS;
using std::atomic_char _LIBCPP_USING_IF_EXISTS;
using std::atomic_schar _LIBCPP_USING_IF_EXISTS;
using std::atomic_uchar _LIBCPP_USING_IF_EXISTS;
using std::atomic_short _LIBCPP_USING_IF_EXISTS;
using std::atomic_ushort _LIBCPP_USING_IF_EXISTS;
using std::atomic_int _LIBCPP_USING_IF_EXISTS;
using std::atomic_uint _LIBCPP_USING_IF_EXISTS;
using std::atomic_long _LIBCPP_USING_IF_EXISTS;
using std::atomic_ulong _LIBCPP_USING_IF_EXISTS;
using std::atomic_llong _LIBCPP_USING_IF_EXISTS;
using std::atomic_ullong _LIBCPP_USING_IF_EXISTS;
#    if _LIBCPP_HAS_CHAR8_T
using std::atomic_char8_t _LIBCPP_USING_IF_EXISTS;
#    endif
using std::atomic_char16_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_char32_t _LIBCPP_USING_IF_EXISTS;
#    if _LIBCPP_HAS_WIDE_CHARACTERS
using std::atomic_wchar_t _LIBCPP_USING_IF_EXISTS;
#    endif

using std::atomic_int8_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_uint8_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_int16_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_uint16_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_int32_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_uint32_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_int64_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_uint64_t _LIBCPP_USING_IF_EXISTS;

using std::atomic_int_least8_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_uint_least8_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_int_least16_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_uint_least16_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_int_least32_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_uint_least32_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_int_least64_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_uint_least64_t _LIBCPP_USING_IF_EXISTS;

using std::atomic_int_fast8_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_uint_fast8_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_int_fast16_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_uint_fast16_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_int_fast32_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_uint_fast32_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_int_fast64_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_uint_fast64_t _LIBCPP_USING_IF_EXISTS;

using std::atomic_intptr_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_uintptr_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_size_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_ptrdiff_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_intmax_t _LIBCPP_USING_IF_EXISTS;
using std::atomic_uintmax_t _LIBCPP_USING_IF_EXISTS;

using std::atomic_compare_exchange_strong _LIBCPP_USING_IF_EXISTS;
using std::atomic_compare_exchange_strong_explicit _LIBCPP_USING_IF_EXISTS;
using std::atomic_compare_exchange_weak _LIBCPP_USING_IF_EXISTS;
using std::atomic_compare_exchange_weak_explicit _LIBCPP_USING_IF_EXISTS;
using std::atomic_exchange _LIBCPP_USING_IF_EXISTS;
using std::atomic_exchange_explicit _LIBCPP_USING_IF_EXISTS;
using std::atomic_fetch_add _LIBCPP_USING_IF_EXISTS;
using std::atomic_fetch_add_explicit _LIBCPP_USING_IF_EXISTS;
using std::atomic_fetch_and _LIBCPP_USING_IF_EXISTS;
using std::atomic_fetch_and_explicit _LIBCPP_USING_IF_EXISTS;
using std::atomic_fetch_or _LIBCPP_USING_IF_EXISTS;
using std::atomic_fetch_xor_explicit _LIBCPP_USING_IF_EXISTS;
using std::atomic_fetch_xor _LIBCPP_USING_IF_EXISTS;
using std::atomic_fetch_or_explicit _LIBCPP_USING_IF_EXISTS;
using std::atomic_fetch_sub _LIBCPP_USING_IF_EXISTS;
using std::atomic_fetch_sub_explicit _LIBCPP_USING_IF_EXISTS;
using std::atomic_flag_clear _LIBCPP_USING_IF_EXISTS;
using std::atomic_flag_clear_explicit _LIBCPP_USING_IF_EXISTS;
using std::atomic_flag_test_and_set _LIBCPP_USING_IF_EXISTS;
using std::atomic_flag_test_and_set_explicit _LIBCPP_USING_IF_EXISTS;
using std::atomic_is_lock_free _LIBCPP_USING_IF_EXISTS;
using std::atomic_load _LIBCPP_USING_IF_EXISTS;
using std::atomic_load_explicit _LIBCPP_USING_IF_EXISTS;
using std::atomic_store _LIBCPP_USING_IF_EXISTS;
using std::atomic_store_explicit _LIBCPP_USING_IF_EXISTS;

using std::atomic_signal_fence _LIBCPP_USING_IF_EXISTS;
using std::atomic_thread_fence _LIBCPP_USING_IF_EXISTS;

#    if defined(__nocturne__)
// In the Nocturne dialect the operations of C's <stdatomic.h> also take plain
// objects, which are not _Atomic. So that a header C and C++ share reads the
// same in both, C++ takes plain objects too, through std::atomic_ref. Objects
// of std::atomic go to the functions of std above.
template <class _Tp>
inline constexpr bool __nocturne_is_std_atomic = false;
template <class _Tp>
inline constexpr bool __nocturne_is_std_atomic<std::atomic<_Tp>> = true;
// The types one instruction reads and writes in place (the rule of C's
// <stdatomic.h>): the size is a power of two of at most 16 bytes, the
// alignment is at least the size, and copying is trivial. The operations that
// write take no const object.
template <class _Tp>
concept __nocturne_plain_atomic =
    !__nocturne_is_std_atomic<std::remove_cv_t<_Tp>> && std::is_trivially_copyable_v<std::remove_cv_t<_Tp>> &&
    std::has_single_bit(sizeof(_Tp)) && sizeof(_Tp) <= 16 && alignof(_Tp) >= sizeof(_Tp);
template <class _Tp>
concept __nocturne_plain_atomic_store = __nocturne_plain_atomic<_Tp> && !std::is_const_v<_Tp>;

// atomic_ref takes a type without cv ([atomics.ref.generic]). The operations
// that only read take const objects too.
template <class _Tp>
_LIBCPP_HIDE_FROM_ABI std::atomic_ref<std::remove_cv_t<_Tp>> __nocturne_atomic_ref(_Tp* __p) noexcept {
  return std::atomic_ref<std::remove_cv_t<_Tp>>(*const_cast<std::remove_cv_t<_Tp>*>(__p));
}

template <__nocturne_plain_atomic _Tp>
_LIBCPP_HIDE_FROM_ABI std::remove_cv_t<_Tp> atomic_load_explicit(_Tp* __p, std::memory_order __o) noexcept {
  return ::__nocturne_atomic_ref(__p).load(__o);
}
template <__nocturne_plain_atomic _Tp>
_LIBCPP_HIDE_FROM_ABI std::remove_cv_t<_Tp> atomic_load(_Tp* __p) noexcept {
  return ::__nocturne_atomic_ref(__p).load();
}
template <__nocturne_plain_atomic_store _Tp>
_LIBCPP_HIDE_FROM_ABI void
atomic_store_explicit(_Tp* __p, std::type_identity_t<std::remove_cv_t<_Tp>> __v, std::memory_order __o) noexcept {
  ::__nocturne_atomic_ref(__p).store(__v, __o);
}
template <__nocturne_plain_atomic_store _Tp>
_LIBCPP_HIDE_FROM_ABI void atomic_store(_Tp* __p, std::type_identity_t<std::remove_cv_t<_Tp>> __v) noexcept {
  ::__nocturne_atomic_ref(__p).store(__v);
}
template <__nocturne_plain_atomic_store _Tp>
_LIBCPP_HIDE_FROM_ABI std::remove_cv_t<_Tp>
atomic_exchange_explicit(_Tp* __p, std::type_identity_t<std::remove_cv_t<_Tp>> __v, std::memory_order __o) noexcept {
  return ::__nocturne_atomic_ref(__p).exchange(__v, __o);
}
template <__nocturne_plain_atomic_store _Tp>
_LIBCPP_HIDE_FROM_ABI std::remove_cv_t<_Tp>
atomic_exchange(_Tp* __p, std::type_identity_t<std::remove_cv_t<_Tp>> __v) noexcept {
  return ::__nocturne_atomic_ref(__p).exchange(__v);
}
template <__nocturne_plain_atomic_store _Tp>
_LIBCPP_HIDE_FROM_ABI bool atomic_compare_exchange_strong_explicit(
    _Tp* __p,
    std::type_identity_t<std::remove_cv_t<_Tp>>* __expected,
    std::type_identity_t<std::remove_cv_t<_Tp>> __desired,
    std::memory_order __success,
    std::memory_order __failure) noexcept {
  return ::__nocturne_atomic_ref(__p).compare_exchange_strong(*__expected, __desired, __success, __failure);
}
template <__nocturne_plain_atomic_store _Tp>
_LIBCPP_HIDE_FROM_ABI bool atomic_compare_exchange_weak_explicit(
    _Tp* __p,
    std::type_identity_t<std::remove_cv_t<_Tp>>* __expected,
    std::type_identity_t<std::remove_cv_t<_Tp>> __desired,
    std::memory_order __success,
    std::memory_order __failure) noexcept {
  return ::__nocturne_atomic_ref(__p).compare_exchange_weak(*__expected, __desired, __success, __failure);
}
template <__nocturne_plain_atomic_store _Tp>
_LIBCPP_HIDE_FROM_ABI bool atomic_compare_exchange_strong(_Tp* __p,
                                                          std::type_identity_t<std::remove_cv_t<_Tp>>* __expected,
                                                          std::type_identity_t<std::remove_cv_t<_Tp>> __desired) noexcept {
  return ::__nocturne_atomic_ref(__p).compare_exchange_strong(*__expected, __desired);
}
template <__nocturne_plain_atomic_store _Tp>
_LIBCPP_HIDE_FROM_ABI bool atomic_compare_exchange_weak(_Tp* __p,
                                                        std::type_identity_t<std::remove_cv_t<_Tp>>* __expected,
                                                        std::type_identity_t<std::remove_cv_t<_Tp>> __desired) noexcept {
  return ::__nocturne_atomic_ref(__p).compare_exchange_weak(*__expected, __desired);
}

// The value of an addition or a subtraction is atomic_ref's difference_type
// (the same type for an integer, ptrdiff_t for a pointer).
#      define _LIBCPP_NOCTURNE_FETCH(__op, __value)                                                                   \
        template <__nocturne_plain_atomic_store _Tp>                                                                   \
        _LIBCPP_HIDE_FROM_ABI std::remove_cv_t<_Tp> atomic_fetch_##__op##_explicit(                                    \
            _Tp* __p, __value __v, std::memory_order __o) noexcept {                                                   \
          return ::__nocturne_atomic_ref(__p).fetch_##__op(__v, __o);                                                  \
        }                                                                                                              \
        template <__nocturne_plain_atomic_store _Tp>                                                                   \
        _LIBCPP_HIDE_FROM_ABI std::remove_cv_t<_Tp> atomic_fetch_##__op(_Tp* __p, __value __v) noexcept {              \
          return ::__nocturne_atomic_ref(__p).fetch_##__op(__v);                                                       \
        }
_LIBCPP_NOCTURNE_FETCH(add, typename std::atomic_ref<std::remove_cv_t<_Tp>>::difference_type)
_LIBCPP_NOCTURNE_FETCH(sub, typename std::atomic_ref<std::remove_cv_t<_Tp>>::difference_type)
_LIBCPP_NOCTURNE_FETCH(and, std::type_identity_t<std::remove_cv_t<_Tp>>)
_LIBCPP_NOCTURNE_FETCH(or, std::type_identity_t<std::remove_cv_t<_Tp>>)
_LIBCPP_NOCTURNE_FETCH(xor, std::type_identity_t<std::remove_cv_t<_Tp>>)
#      undef _LIBCPP_NOCTURNE_FETCH
#    endif


#    if defined(__nocturne__)
} // extern "C++"
#    endif

#  elif !defined(__cplusplus) || defined(_LIBCPP_COMPILER_CLANG_BASED)

// Before C++23, we include the next <stdatomic.h> on the path to avoid hijacking
// the header. We do this because Clang has historically shipped a <stdatomic.h>
// header that would be available in all Standard modes, and we don't want to
// break that use case.
#    if __has_include_next(<stdatomic.h>)
#      include_next <stdatomic.h>
#    endif

#  endif // defined(__cplusplus) && _LIBCPP_STD_VER >= 23
#endif   // defined(__cplusplus) && __cplusplus < 201103L && defined(_LIBCPP_USE_FROZEN_CXX03_HEADERS)

#endif // _LIBCPP_STDATOMIC_H
