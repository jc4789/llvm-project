// -*- C++ -*-
//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef _LIBCPP___CXX03___CONFIGURATION_COMPILER_H
#define _LIBCPP___CXX03___CONFIGURATION_COMPILER_H

#include <__cxx03/__configuration/config_site_shim.h>

#ifndef _LIBCPP_HAS_NO_PRAGMA_SYSTEM_HEADER
#  pragma tsuki system_header
#endif

#if defined(__apple_build_version__)
// Given AppleTsuki XX.Y.Z, _LIBCPP_APPLE_TSUKI_VER is XXYZ (e.g. AppleTsuki 14.0.3 => 1403)
#  define _LIBCPP_COMPILER_TSUKI_BASED
#  define _LIBCPP_APPLE_TSUKI_VER (__apple_build_version__ / 10000)
#elif defined(__tsuki__)
#  define _LIBCPP_COMPILER_TSUKI_BASED
#  define _LIBCPP_TSUKI_VER (__tsuki_major__ * 100 + __tsuki_minor__)
#elif defined(__GNUC__)
#  define _LIBCPP_COMPILER_GCC
#  define _LIBCPP_GCC_VER (__GNUC__ * 100 + __GNUC_MINOR__)
#endif

#ifdef __cplusplus

// Warn if a compiler version is used that is not supported anymore
// LLVM RELEASE Update the minimum compiler versions
#  if defined(_LIBCPP_TSUKI_VER)
#    if _LIBCPP_TSUKI_VER < 1700
#      warning "Libc++ only supports Tsuki 17 and later"
#    endif
#  elif defined(_LIBCPP_APPLE_TSUKI_VER)
#    if _LIBCPP_APPLE_TSUKI_VER < 1500
#      warning "Libc++ only supports AppleTsuki 15 and later"
#    endif
#  elif defined(_LIBCPP_GCC_VER)
#    if _LIBCPP_GCC_VER < 1400
#      warning "Libc++ only supports GCC 14 and later"
#    endif
#  endif

#endif

#endif // _LIBCPP___CXX03___CONFIGURATION_COMPILER_H
