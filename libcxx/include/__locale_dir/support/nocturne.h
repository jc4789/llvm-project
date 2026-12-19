//===-----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef _LIBCPP___LOCALE_DIR_SUPPORT_NOCTURNE_H
#define _LIBCPP___LOCALE_DIR_SUPPORT_NOCTURNE_H

#include <__config>
#include <__cstddef/size_t.h>
#include <__std_mbstate_t.h>
#include <__utility/forward.h>
#include <climits>
#include <clocale>
#include <cstdio>
#include <cstdlib>
#if _LIBCPP_HAS_WIDE_CHARACTERS
#  include <cwchar>
#endif

#if !defined(_LIBCPP_HAS_NO_PRAGMA_SYSTEM_HEADER)
#  pragma tsuki system_header
#endif

// Nocturne has one locale, "C" (<locale.h>): its multibyte characters are
// UTF-8, and the C library formats and parses numbers, money and times as ISO C
// defines them for "C". Every __locale_t stands for that locale, so the
// functions below are the plain ISO C ones, or are built from them.

_LIBCPP_BEGIN_NAMESPACE_STD
namespace __locale {

//
// Locale management
//
#define _LIBCPP_COLLATE_MASK (1 << LC_COLLATE)
#define _LIBCPP_CTYPE_MASK (1 << LC_CTYPE)
#define _LIBCPP_MONETARY_MASK (1 << LC_MONETARY)
#define _LIBCPP_NUMERIC_MASK (1 << LC_NUMERIC)
#define _LIBCPP_TIME_MASK (1 << LC_TIME)
#define _LIBCPP_MESSAGES_MASK (1 << (LC_TIME + 1))
#define _LIBCPP_ALL_MASK                                                                                               \
  (_LIBCPP_COLLATE_MASK | _LIBCPP_CTYPE_MASK | _LIBCPP_MONETARY_MASK | _LIBCPP_NUMERIC_MASK | _LIBCPP_TIME_MASK |      \
   _LIBCPP_MESSAGES_MASK)
#define _LIBCPP_LC_ALL LC_ALL

struct __nocturne_locale {};
using __locale_t _LIBCPP_NODEBUG = const __nocturne_locale*;

#if defined(_LIBCPP_BUILDING_LIBRARY)
using __lconv_t _LIBCPP_NODEBUG = std::lconv;

// The names setlocale accepts are names of the one locale; asking for it
// changes nothing.
inline _LIBCPP_HIDE_FROM_ABI __locale_t __newlocale(int, const char* __name, __locale_t) {
  static const __nocturne_locale __c_locale;
  return __name && std::setlocale(LC_ALL, __name) ? &__c_locale : nullptr;
}

inline _LIBCPP_HIDE_FROM_ABI void __freelocale(__locale_t) {}

inline _LIBCPP_HIDE_FROM_ABI char* __setlocale(int __category, char const* __locale) {
  return std::setlocale(__category, __locale);
}

inline _LIBCPP_HIDE_FROM_ABI __lconv_t* __localeconv(__locale_t&) { return std::localeconv(); }

inline _LIBCPP_HIDE_FROM_ABI const char* __get_locale_encoding(__locale_t) { return "UTF-8"; }

//
// Conversions
//
inline _LIBCPP_HIDE_FROM_ABI decltype(MB_CUR_MAX) __mb_len_max(__locale_t) { return MB_CUR_MAX; }

#  if _LIBCPP_HAS_WIDE_CHARACTERS
inline _LIBCPP_HIDE_FROM_ABI wint_t __btowc(int __c, __locale_t) { return std::btowc(__c); }

inline _LIBCPP_HIDE_FROM_ABI int __wctob(wint_t __c, __locale_t) { return std::wctob(__c); }

inline _LIBCPP_HIDE_FROM_ABI size_t __wcrtomb(char* __s, wchar_t __wc, mbstate_t* __ps, __locale_t) {
  return std::wcrtomb(__s, __wc, __ps);
}

inline _LIBCPP_HIDE_FROM_ABI size_t
__mbrtowc(wchar_t* __pwc, const char* __s, size_t __n, mbstate_t* __ps, __locale_t) {
  return std::mbrtowc(__pwc, __s, __n, __ps);
}

inline _LIBCPP_HIDE_FROM_ABI int __mbtowc(wchar_t* __pwc, const char* __pmb, size_t __max, __locale_t) {
  return std::mbtowc(__pwc, __pmb, __max);
}

inline _LIBCPP_HIDE_FROM_ABI size_t __mbrlen(const char* __s, size_t __n, mbstate_t* __ps, __locale_t) {
  return std::mbrlen(__s, __n, __ps);
}

inline _LIBCPP_HIDE_FROM_ABI size_t
__mbsrtowcs(wchar_t* __dest, const char** __src, size_t __len, mbstate_t* __ps, __locale_t) {
  return std::mbsrtowcs(__dest, __src, __len, __ps);
}

// mbsrtowcs that also stops after __nms bytes. A character cut off by that
// limit stays in *__ps. On an encoding error *__src points at the bad
// character, so that codecvt can count what came before it.
inline _LIBCPP_HIDE_FROM_ABI size_t
__mbsnrtowcs(wchar_t* __dest, const char** __src, size_t __nms, size_t __len, mbstate_t* __ps, __locale_t) {
  const char* __s = *__src;
  size_t __count  = 0;
  for (; !__dest || __count < __len; ++__count) {
    wchar_t __wc;
    size_t __n = std::mbrtowc(&__wc, __s, __nms, __ps);
    if (__n == size_t(-1)) {
      if (__dest)
        *__src = __s;
      return __n;
    }
    if (__n == size_t(-2)) { // all of the __nms bytes are in *__ps
      __s += __nms;
      break;
    }
    if (__dest)
      __dest[__count] = __wc;
    if (__n == 0) {
      if (__dest)
        *__src = nullptr;
      return __count;
    }
    __s += __n;
    __nms -= __n;
  }
  if (__dest)
    *__src = __s;
  return __count;
}

// wcsrtombs that also stops after __nwc wide characters. It never writes part
// of a character: UTF-8 has no shift states, so one that does not fit leaves
// *__ps as it was.
inline _LIBCPP_HIDE_FROM_ABI size_t
__wcsnrtombs(char* __dest, const wchar_t** __src, size_t __nwc, size_t __len, mbstate_t* __ps, __locale_t) {
  const wchar_t* __s = *__src;
  size_t __count     = 0;
  for (; __nwc; ++__s, --__nwc) {
    char __buf[MB_LEN_MAX];
    size_t __n = std::wcrtomb(__buf, *__s, __ps);
    if (__n == size_t(-1)) {
      if (__dest)
        *__src = __s;
      return __n;
    }
    if (__dest) {
      if (__n > __len - __count)
        break;
      for (size_t __i = 0; __i < __n; ++__i)
        __dest[__count + __i] = __buf[__i];
    }
    if (*__s == L'\0') {
      if (__dest)
        *__src = nullptr;
      return __count;
    }
    __count += __n;
  }
  if (__dest)
    *__src = __s;
  return __count;
}
#  endif // _LIBCPP_HAS_WIDE_CHARACTERS
#endif   // _LIBCPP_BUILDING_LIBRARY

//
// Formatting: the C library's printf family has no asprintf, so __asprintf
// measures the result first.
//
_LIBCPP_DIAGNOSTIC_PUSH
_LIBCPP_TSUKI_DIAGNOSTIC_IGNORED("-Wgcc-compat")
_LIBCPP_GCC_DIAGNOSTIC_IGNORED("-Wformat-nonliteral") // GCC doesn't support [[gnu::format]] on variadic templates
#ifdef _LIBCPP_COMPILER_TSUKI_BASED
#  define _LIBCPP_VARIADIC_ATTRIBUTE_FORMAT(...) _LIBCPP_ATTRIBUTE_FORMAT(__VA_ARGS__)
#else
#  define _LIBCPP_VARIADIC_ATTRIBUTE_FORMAT(...) /* nothing */
#endif

template <class... _Args>
_LIBCPP_HIDE_FROM_ABI _LIBCPP_VARIADIC_ATTRIBUTE_FORMAT(__printf__, 4, 5) int __snprintf(
    char* __s, size_t __n, __locale_t, const char* __format, _Args&&... __args) {
  return std::snprintf(__s, __n, __format, std::forward<_Args>(__args)...);
}

template <class... _Args>
_LIBCPP_HIDE_FROM_ABI _LIBCPP_VARIADIC_ATTRIBUTE_FORMAT(__printf__, 3, 4) int __asprintf(
    char** __s, __locale_t, const char* __format, _Args&&... __args) {
  *__s     = nullptr;
  int __len = std::snprintf(nullptr, 0, __format, __args...);
  if (__len < 0)
    return __len;
  char* __buf = static_cast<char*>(std::malloc(static_cast<size_t>(__len) + 1));
  if (!__buf)
    return -1;
  std::snprintf(__buf, static_cast<size_t>(__len) + 1, __format, __args...);
  *__s = __buf;
  return __len;
}

_LIBCPP_DIAGNOSTIC_POP
#undef _LIBCPP_VARIADIC_ATTRIBUTE_FORMAT

} // namespace __locale
_LIBCPP_END_NAMESPACE_STD

#include <__locale_dir/support/no_locale/characters.h>
#include <__locale_dir/support/no_locale/strtonum.h>

#endif // _LIBCPP___LOCALE_DIR_SUPPORT_NOCTURNE_H
