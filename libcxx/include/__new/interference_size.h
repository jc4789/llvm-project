//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef _LIBCPP___NEW_INTERFERENCE_SIZE_H
#define _LIBCPP___NEW_INTERFERENCE_SIZE_H

#include <__config>
#include <__cstddef/size_t.h>

#if !defined(_LIBCPP_HAS_NO_PRAGMA_SYSTEM_HEADER)
#  pragma GCC system_header
#endif

_LIBCPP_BEGIN_NAMESPACE_STD

#if _LIBCPP_STD_VER >= 17

#  if defined(__nocturne__)
inline constexpr size_t hardware_destructive_interference_size  = 128;
inline constexpr size_t hardware_constructive_interference_size = 64;
static_assert(__GCC_DESTRUCTIVE_SIZE == hardware_destructive_interference_size,
              "Nocturne __GCC_DESTRUCTIVE_SIZE must be 128");
static_assert(__GCC_CONSTRUCTIVE_SIZE == hardware_constructive_interference_size,
              "Nocturne __GCC_CONSTRUCTIVE_SIZE must be 64");
#  else
inline constexpr size_t hardware_destructive_interference_size  = __GCC_DESTRUCTIVE_SIZE;
inline constexpr size_t hardware_constructive_interference_size = __GCC_CONSTRUCTIVE_SIZE;
#  endif

#endif // _LIBCPP_STD_VER >= 17

_LIBCPP_END_NAMESPACE_STD

#endif // _LIBCPP___NEW_INTERFERENCE_SIZE_H
