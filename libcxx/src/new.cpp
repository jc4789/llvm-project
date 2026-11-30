//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "include/aligned_alloc.h"
#include "include/overridable_function.h"
#include <__assert>
#include <cstddef>
#include <cstdlib>
#include <new>

#if !defined(__GLIBCXX__) && !defined(_LIBCPP_ABI_VCRUNTIME)

// The code below is copied as-is into libc++abi's libcxxabi/src/stdlib_new_delete.cpp
// file. The version in this file is the canonical one.

inline void __throw_bad_alloc_shim() { std::__throw_bad_alloc(); }

#  define _LIBCPP_ASSERT_SHIM(expr, str) _LIBCPP_ASSERT(expr, str)

#  if defined(__nocturne__)
// .NOS（docs/records/nos-20261127/sekkei.md の 2.2）：置き換えられる 20 の形は、
// C++ のランタイム（cxx.NLIB）が、置き換えられるエクスポート
// （NOS_EXPORT_REPLACEABLE）として公開の名前でエクスポートし、プログラムが
// 定義すれば、カーネルがプロセスの全部の参照をプログラムの定義に結ぶ。だから
// ここでは標準の実装を内部の名前（C の名前）で定義し、公開の名前はどの
// オブジェクトも定義しない。本体の ::operator new などの呼び出しと、ライブラリーの
// ほかの所の確保は、定義の無い公開の名前への参照のままで、リンカーが自分の
// 提供者へのインポート（NOS_IMPORT_OWN）にする。内部の名前と公開の名前の対応は、
// Nocturne の木の ports/llvm/cxx.exports にある。
// Nocturne rejects [[gnu::weak]] / __attribute__((weak)); replacement is handled
// via NOS_EXPORT_REPLACEABLE, so emit strong definitions for the internal names.
#    undef OVERRIDABLE_FUNCTION
#    define OVERRIDABLE_FUNCTION
#    define _LIBCPP_NEW_DELETE_WEAK
#    define _LIBCPP_NEW_DELETE_NAME(standard, internal) internal
#    define _LIBCPP_NEW_DELETE_BEGIN _Pragma("GCC visibility push(default)") extern "C" {
#    define _LIBCPP_NEW_DELETE_END } _Pragma("GCC visibility pop")
#  else
#    define _LIBCPP_NEW_DELETE_WEAK [[gnu::weak]]
#    define _LIBCPP_NEW_DELETE_NAME(standard, internal) standard
#    define _LIBCPP_NEW_DELETE_BEGIN
#    define _LIBCPP_NEW_DELETE_END
#  endif

// ------------------ BEGIN COPY ------------------
// Implement all new and delete operators as weak definitions
// in this shared library, so that they can be overridden by programs
// that define non-weak copies of the functions.

_LIBCPP_NEW_DELETE_BEGIN

static void* operator_new_impl(std::size_t size) {
  if (size == 0)
    size = 1;
  void* p;
  while ((p = std::malloc(size)) == nullptr) {
    // If malloc fails and there is a new_handler,
    // call it to try free up memory.
    std::new_handler nh = std::get_new_handler();
    if (nh)
      nh();
    else
      break;
  }
  return p;
}

OVERRIDABLE_FUNCTION void* _LIBCPP_NEW_DELETE_NAME(operator new, __nocturne_cxx_new)(std::size_t size) _THROW_BAD_ALLOC {
  void* p = operator_new_impl(size);
  if (p == nullptr)
    __throw_bad_alloc_shim();
  return p;
}

_LIBCPP_NEW_DELETE_WEAK void* _LIBCPP_NEW_DELETE_NAME(operator new, __nocturne_cxx_new_nothrow)(size_t size, const std::nothrow_t&) noexcept {
#  if !_LIBCPP_HAS_EXCEPTIONS
#    if _LIBCPP_CAN_DETECT_OVERRIDDEN_FUNCTION
  _LIBCPP_ASSERT_SHIM(
      (!std::__is_function_overridden < void*(std::size_t), &operator new>()),
      "libc++ was configured with exceptions disabled and `operator new(size_t)` has been overridden, "
      "but `operator new(size_t, nothrow_t)` has not been overridden. This is problematic because "
      "`operator new(size_t, nothrow_t)` must call `operator new(size_t)`, which will terminate in case "
      "it fails to allocate, making it impossible for `operator new(size_t, nothrow_t)` to fulfill its "
      "contract (since it should return nullptr upon failure). Please make sure you override "
      "`operator new(size_t, nothrow_t)` as well.");
#    endif

  return operator_new_impl(size);
#  else
  void* p = nullptr;
  try {
    p = ::operator new(size);
  } catch (...) {
  }
  return p;
#  endif
}

OVERRIDABLE_FUNCTION void* _LIBCPP_NEW_DELETE_NAME(operator new[], __nocturne_cxx_new_array)(size_t size) _THROW_BAD_ALLOC { return ::operator new(size); }

_LIBCPP_NEW_DELETE_WEAK void* _LIBCPP_NEW_DELETE_NAME(operator new[], __nocturne_cxx_new_array_nothrow)(size_t size, const std::nothrow_t&) noexcept {
#  if !_LIBCPP_HAS_EXCEPTIONS
#    if _LIBCPP_CAN_DETECT_OVERRIDDEN_FUNCTION
  _LIBCPP_ASSERT_SHIM(
      (!std::__is_function_overridden < void*(std::size_t), &operator new[]>()),
      "libc++ was configured with exceptions disabled and `operator new[](size_t)` has been overridden, "
      "but `operator new[](size_t, nothrow_t)` has not been overridden. This is problematic because "
      "`operator new[](size_t, nothrow_t)` must call `operator new[](size_t)`, which will terminate in case "
      "it fails to allocate, making it impossible for `operator new[](size_t, nothrow_t)` to fulfill its "
      "contract (since it should return nullptr upon failure). Please make sure you override "
      "`operator new[](size_t, nothrow_t)` as well.");
#    endif

  return operator_new_impl(size);
#  else
  void* p = nullptr;
  try {
    p = ::operator new[](size);
  } catch (...) {
  }
  return p;
#  endif
}

_LIBCPP_NEW_DELETE_WEAK void _LIBCPP_NEW_DELETE_NAME(operator delete, __nocturne_cxx_delete)(void* ptr) noexcept { std::free(ptr); }

_LIBCPP_NEW_DELETE_WEAK void _LIBCPP_NEW_DELETE_NAME(operator delete, __nocturne_cxx_delete_nothrow)(void* ptr, const std::nothrow_t&) noexcept { ::operator delete(ptr); }

_LIBCPP_NEW_DELETE_WEAK void _LIBCPP_NEW_DELETE_NAME(operator delete, __nocturne_cxx_delete_sized)(void* ptr, size_t) noexcept { ::operator delete(ptr); }

_LIBCPP_NEW_DELETE_WEAK void _LIBCPP_NEW_DELETE_NAME(operator delete[], __nocturne_cxx_delete_array)(void* ptr) noexcept { ::operator delete(ptr); }

_LIBCPP_NEW_DELETE_WEAK void _LIBCPP_NEW_DELETE_NAME(operator delete[], __nocturne_cxx_delete_array_nothrow)(void* ptr, const std::nothrow_t&) noexcept { ::operator delete[](ptr); }

_LIBCPP_NEW_DELETE_WEAK void _LIBCPP_NEW_DELETE_NAME(operator delete[], __nocturne_cxx_delete_array_sized)(void* ptr, size_t) noexcept { ::operator delete[](ptr); }

#  if _LIBCPP_HAS_LIBRARY_ALIGNED_ALLOCATION

static void* operator_new_aligned_impl(std::size_t size, std::align_val_t alignment) {
  if (size == 0)
    size = 1;
  if (static_cast<size_t>(alignment) < sizeof(void*))
    alignment = std::align_val_t(sizeof(void*));

  // Try allocating memory. If allocation fails and there is a new_handler,
  // call it to try free up memory, and try again until it succeeds, or until
  // the new_handler decides to terminate.
  void* p;
  while ((p = std::__libcpp_aligned_alloc(static_cast<std::size_t>(alignment), size)) == nullptr) {
    std::new_handler nh = std::get_new_handler();
    if (nh)
      nh();
    else
      break;
  }
  return p;
}

OVERRIDABLE_FUNCTION void* _LIBCPP_NEW_DELETE_NAME(operator new, __nocturne_cxx_new_aligned)(std::size_t size, std::align_val_t alignment) _THROW_BAD_ALLOC {
  void* p = operator_new_aligned_impl(size, alignment);
  if (p == nullptr)
    __throw_bad_alloc_shim();
  return p;
}

_LIBCPP_NEW_DELETE_WEAK void* _LIBCPP_NEW_DELETE_NAME(operator new, __nocturne_cxx_new_aligned_nothrow)(size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept {
#    if !_LIBCPP_HAS_EXCEPTIONS
#      if _LIBCPP_CAN_DETECT_OVERRIDDEN_FUNCTION
  _LIBCPP_ASSERT_SHIM(
      (!std::__is_function_overridden < void*(std::size_t, std::align_val_t), &operator new>()),
      "libc++ was configured with exceptions disabled and `operator new(size_t, align_val_t)` has been overridden, "
      "but `operator new(size_t, align_val_t, nothrow_t)` has not been overridden. This is problematic because "
      "`operator new(size_t, align_val_t, nothrow_t)` must call `operator new(size_t, align_val_t)`, which will "
      "terminate in case it fails to allocate, making it impossible for `operator new(size_t, align_val_t, nothrow_t)` "
      "to fulfill its contract (since it should return nullptr upon failure). Please make sure you override "
      "`operator new(size_t, align_val_t, nothrow_t)` as well.");
#      endif

  return operator_new_aligned_impl(size, alignment);
#    else
  void* p = nullptr;
  try {
    p = ::operator new(size, alignment);
  } catch (...) {
  }
  return p;
#    endif
}

OVERRIDABLE_FUNCTION void* _LIBCPP_NEW_DELETE_NAME(operator new[], __nocturne_cxx_new_array_aligned)(size_t size, std::align_val_t alignment) _THROW_BAD_ALLOC {
  return ::operator new(size, alignment);
}

_LIBCPP_NEW_DELETE_WEAK void* _LIBCPP_NEW_DELETE_NAME(operator new[], __nocturne_cxx_new_array_aligned_nothrow)(size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept {
#    if !_LIBCPP_HAS_EXCEPTIONS
#      if _LIBCPP_CAN_DETECT_OVERRIDDEN_FUNCTION
  _LIBCPP_ASSERT_SHIM(
      (!std::__is_function_overridden < void*(std::size_t, std::align_val_t), &operator new[]>()),
      "libc++ was configured with exceptions disabled and `operator new[](size_t, align_val_t)` has been overridden, "
      "but `operator new[](size_t, align_val_t, nothrow_t)` has not been overridden. This is problematic because "
      "`operator new[](size_t, align_val_t, nothrow_t)` must call `operator new[](size_t, align_val_t)`, which will "
      "terminate in case it fails to allocate, making it impossible for `operator new[](size_t, align_val_t, "
      "nothrow_t)` to fulfill its contract (since it should return nullptr upon failure). Please make sure you "
      "override `operator new[](size_t, align_val_t, nothrow_t)` as well.");
#      endif

  return operator_new_aligned_impl(size, alignment);
#    else
  void* p = nullptr;
  try {
    p = ::operator new[](size, alignment);
  } catch (...) {
  }
  return p;
#    endif
}

_LIBCPP_NEW_DELETE_WEAK void _LIBCPP_NEW_DELETE_NAME(operator delete, __nocturne_cxx_delete_aligned)(void* ptr, std::align_val_t) noexcept { std::__libcpp_aligned_free(ptr); }

_LIBCPP_NEW_DELETE_WEAK void _LIBCPP_NEW_DELETE_NAME(operator delete, __nocturne_cxx_delete_aligned_nothrow)(void* ptr, std::align_val_t alignment, const std::nothrow_t&) noexcept {
  ::operator delete(ptr, alignment);
}

_LIBCPP_NEW_DELETE_WEAK void _LIBCPP_NEW_DELETE_NAME(operator delete, __nocturne_cxx_delete_sized_aligned)(void* ptr, size_t, std::align_val_t alignment) noexcept {
  ::operator delete(ptr, alignment);
}

_LIBCPP_NEW_DELETE_WEAK void _LIBCPP_NEW_DELETE_NAME(operator delete[], __nocturne_cxx_delete_array_aligned)(void* ptr, std::align_val_t alignment) noexcept {
  ::operator delete(ptr, alignment);
}

_LIBCPP_NEW_DELETE_WEAK void _LIBCPP_NEW_DELETE_NAME(operator delete[], __nocturne_cxx_delete_array_aligned_nothrow)(void* ptr, std::align_val_t alignment, const std::nothrow_t&) noexcept {
  ::operator delete[](ptr, alignment);
}

_LIBCPP_NEW_DELETE_WEAK void _LIBCPP_NEW_DELETE_NAME(operator delete[], __nocturne_cxx_delete_array_sized_aligned)(void* ptr, size_t, std::align_val_t alignment) noexcept {
  ::operator delete[](ptr, alignment);
}

#  endif // _LIBCPP_HAS_LIBRARY_ALIGNED_ALLOCATION

_LIBCPP_NEW_DELETE_END
// ------------------ END COPY ------------------

#endif // !__GLIBCXX__ && !_LIBCPP_ABI_VCRUNTIME
