//===-- int_math.h - internal math inlines --------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file is not part of the interface of this library.
//
// This file defines substitutes for the libm functions used in some of the
// compiler-rt implementations, defined in such a way that there is not a direct
// dependency on libm or math.h. Instead, we use the compiler builtin versions
// where available. This reduces our dependencies on the system SDK by foisting
// the responsibility onto the compiler.
//
//===----------------------------------------------------------------------===//

#ifndef INT_MATH_H
#define INT_MATH_H

// 分類と符号と絶対値は、<math.h> の型で選ぶマクロと関数（C23 の 7.12）。tsuki は
// copysign と fabs をライブラリーの関数として呼ばず、命令にする。
#include "int_types.h"
#include <math.h>

#if defined(DOUBLE_PRECISION)
#define CRT_INFINITY HUGE_VAL
#else
#define CRT_INFINITY HUGE_VALF
#endif

#if defined(CRT_HAS_IEEE_TF) && !defined(CRT_LDBL_128BIT)
// _Float128 は <math.h> の型に無いので、binary128 の bit で分ける（C23 の H.2.1：
// 符号 1 bit、指数 15 bit、仮数 112 bit）。
#define CRT_F128_SIGN ((tu_int)1 << 127)
#define CRT_F128_INFINITY ((tu_int)0x7FFF << 112)
typedef union {
  tu_int bits;
  tf_float f;
} crt_f128_bits;
static inline tu_int crt_magnitudef128(tf_float x) {
  crt_f128_bits b = {.f = x};
  return b.bits & ~CRT_F128_SIGN;
}
static inline int crt_isfinitef128(tf_float x) {
  return crt_magnitudef128(x) < CRT_F128_INFINITY;
}
static inline int crt_isinff128(tf_float x) {
  return crt_magnitudef128(x) == CRT_F128_INFINITY;
}
static inline int crt_isnanf128(tf_float x) {
  return crt_magnitudef128(x) > CRT_F128_INFINITY;
}
static inline tf_float crt_fabsf128(tf_float x) {
  crt_f128_bits b = {.f = x};
  b.bits &= ~CRT_F128_SIGN;
  return b.f;
}
static inline tf_float crt_copysignf128(tf_float x, tf_float y) {
  crt_f128_bits m = {.f = x}, s = {.f = y};
  m.bits = (m.bits & ~CRT_F128_SIGN) | (s.bits & CRT_F128_SIGN);
  return m.f;
}
#define crt_isfinite(x)                                                        \
  _Generic((x), tf_float: crt_isfinitef128((tf_float)(x)), default: isfinite(x))
#define crt_isinf(x)                                                           \
  _Generic((x), tf_float: crt_isinff128((tf_float)(x)), default: isinf(x))
#define crt_isnan(x)                                                           \
  _Generic((x), tf_float: crt_isnanf128((tf_float)(x)), default: isnan(x))
#else
#define crt_isfinite(x) isfinite((x))
#define crt_isinf(x) isinf((x))
#define crt_isnan(x) isnan((x))
#endif

#define crt_copysign(x, y) copysign((x), (y))
#define crt_copysignf(x, y) copysignf((x), (y))
#define crt_copysignl(x, y) copysignl((x), (y))

#define crt_fabs(x) fabs((x))
#define crt_fabsf(x) fabsf((x))
#define crt_fabsl(x) fabsl((x))

#endif // INT_MATH_H
