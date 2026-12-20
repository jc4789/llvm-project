/*===---- stdbit.h - bit and byte utilities --------------------------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-FileCopyrightText: Nocturne contributors
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * <stdbit.h>（C23 の 7.18）。どの名前もコンパイラーの演算で、どの実行環境でも、呼び出しではなくその場の命令になる。
 * 型を選ぶ名前は、どの符号なしの整数の型（bool を除く。uint32_t のような拡張の整数の型と _BitInt を含む）も受ける。
 */

#ifndef __STDBIT_H
#define __STDBIT_H

#define __STDC_VERSION_STDBIT_H__ 202311L

#define __STDC_ENDIAN_LITTLE__ 1234
#define __STDC_ENDIAN_BIG__ 4321
#if defined(__LITTLE_ENDIAN__)
#define __STDC_ENDIAN_NATIVE__ __STDC_ENDIAN_LITTLE__
#else
#define __STDC_ENDIAN_NATIVE__ __STDC_ENDIAN_BIG__
#endif

#ifdef __cplusplus
#define __STDBIT_FUNCTION [[clang::always_inline]] static constexpr inline
#else
#define __STDBIT_FUNCTION [[clang::always_inline]] static inline
#endif

/* 型 __type の、名前の終わりが __suffix の 16 の関数（C2y の回転を含む）。 */
#define __STDBIT_TYPED(__suffix, __type)                                       \
  __STDBIT_FUNCTION unsigned int stdc_leading_zeros_##__suffix(__type __v) {   \
    return __builtin_stdc_leading_zeros(__v);                                  \
  }                                                                            \
  __STDBIT_FUNCTION unsigned int stdc_leading_ones_##__suffix(__type __v) {    \
    return __builtin_stdc_leading_ones(__v);                                   \
  }                                                                            \
  __STDBIT_FUNCTION unsigned int stdc_trailing_zeros_##__suffix(__type __v) {  \
    return __builtin_stdc_trailing_zeros(__v);                                 \
  }                                                                            \
  __STDBIT_FUNCTION unsigned int stdc_trailing_ones_##__suffix(__type __v) {   \
    return __builtin_stdc_trailing_ones(__v);                                  \
  }                                                                            \
  __STDBIT_FUNCTION unsigned int stdc_first_leading_zero_##__suffix(           \
      __type __v) {                                                            \
    return __builtin_stdc_first_leading_zero(__v);                             \
  }                                                                            \
  __STDBIT_FUNCTION unsigned int stdc_first_leading_one_##__suffix(            \
      __type __v) {                                                            \
    return __builtin_stdc_first_leading_one(__v);                              \
  }                                                                            \
  __STDBIT_FUNCTION unsigned int stdc_first_trailing_zero_##__suffix(          \
      __type __v) {                                                            \
    return __builtin_stdc_first_trailing_zero(__v);                            \
  }                                                                            \
  __STDBIT_FUNCTION unsigned int stdc_first_trailing_one_##__suffix(           \
      __type __v) {                                                            \
    return __builtin_stdc_first_trailing_one(__v);                             \
  }                                                                            \
  __STDBIT_FUNCTION unsigned int stdc_count_zeros_##__suffix(__type __v) {     \
    return __builtin_stdc_count_zeros(__v);                                    \
  }                                                                            \
  __STDBIT_FUNCTION unsigned int stdc_count_ones_##__suffix(__type __v) {      \
    return __builtin_stdc_count_ones(__v);                                     \
  }                                                                            \
  __STDBIT_FUNCTION bool stdc_has_single_bit_##__suffix(__type __v) {          \
    return __builtin_stdc_has_single_bit(__v);                                 \
  }                                                                            \
  __STDBIT_FUNCTION unsigned int stdc_bit_width_##__suffix(__type __v) {       \
    return __builtin_stdc_bit_width(__v);                                      \
  }                                                                            \
  __STDBIT_FUNCTION __type stdc_bit_floor_##__suffix(__type __v) {             \
    return __builtin_stdc_bit_floor(__v);                                      \
  }                                                                            \
  __STDBIT_FUNCTION __type stdc_bit_ceil_##__suffix(__type __v) {              \
    return __builtin_stdc_bit_ceil(__v);                                       \
  }                                                                            \
  __STDBIT_FUNCTION __type stdc_rotate_left_##__suffix(__type __v,             \
                                                      unsigned int __c) {      \
    return __builtin_stdc_rotate_left(__v, __c);                               \
  }                                                                            \
  __STDBIT_FUNCTION __type stdc_rotate_right_##__suffix(__type __v,            \
                                                       unsigned int __c) {     \
    return __builtin_stdc_rotate_right(__v, __c);                              \
  }

__STDBIT_TYPED(uc, unsigned char)
__STDBIT_TYPED(us, unsigned short)
__STDBIT_TYPED(ui, unsigned int)
__STDBIT_TYPED(ul, unsigned long)
__STDBIT_TYPED(ull, unsigned long long)

#undef __STDBIT_TYPED

#ifdef __cplusplus

/* テンプレートは C++ の結び付きを要る（C++23 [temp.pre]）。extern "C" の中から読まれても C++ の結び付きにする。 */
extern "C++" {

#define __STDBIT_GENERIC(__name)                                               \
  template <class __T>                                                         \
  __STDBIT_FUNCTION auto stdc_##__name(__T __v) noexcept {                     \
    return __builtin_stdc_##__name(__v);                                       \
  }

__STDBIT_GENERIC(leading_zeros)
__STDBIT_GENERIC(leading_ones)
__STDBIT_GENERIC(trailing_zeros)
__STDBIT_GENERIC(trailing_ones)
__STDBIT_GENERIC(first_leading_zero)
__STDBIT_GENERIC(first_leading_one)
__STDBIT_GENERIC(first_trailing_zero)
__STDBIT_GENERIC(first_trailing_one)
__STDBIT_GENERIC(count_zeros)
__STDBIT_GENERIC(count_ones)
__STDBIT_GENERIC(has_single_bit)
__STDBIT_GENERIC(bit_width)
__STDBIT_GENERIC(bit_floor)
__STDBIT_GENERIC(bit_ceil)

#define __STDBIT_ROTATE(__name)                                                \
  template <class __T, class __C>                                              \
  __STDBIT_FUNCTION __T stdc_##__name(__T __v, __C __c) noexcept {             \
    return __builtin_stdc_##__name(__v, __c);                                  \
  }

__STDBIT_ROTATE(rotate_left)
__STDBIT_ROTATE(rotate_right)

#undef __STDBIT_ROTATE
#undef __STDBIT_GENERIC

} /* extern "C++" */

#else

#define stdc_leading_zeros(__v) __builtin_stdc_leading_zeros(__v)
#define stdc_leading_ones(__v) __builtin_stdc_leading_ones(__v)
#define stdc_trailing_zeros(__v) __builtin_stdc_trailing_zeros(__v)
#define stdc_trailing_ones(__v) __builtin_stdc_trailing_ones(__v)
#define stdc_first_leading_zero(__v) __builtin_stdc_first_leading_zero(__v)
#define stdc_first_leading_one(__v) __builtin_stdc_first_leading_one(__v)
#define stdc_first_trailing_zero(__v) __builtin_stdc_first_trailing_zero(__v)
#define stdc_first_trailing_one(__v) __builtin_stdc_first_trailing_one(__v)
#define stdc_count_zeros(__v) __builtin_stdc_count_zeros(__v)
#define stdc_count_ones(__v) __builtin_stdc_count_ones(__v)
#define stdc_has_single_bit(__v) __builtin_stdc_has_single_bit(__v)
#define stdc_bit_width(__v) __builtin_stdc_bit_width(__v)
#define stdc_bit_floor(__v) __builtin_stdc_bit_floor(__v)
#define stdc_bit_ceil(__v) __builtin_stdc_bit_ceil(__v)
#define stdc_rotate_left(__v, __c) __builtin_stdc_rotate_left(__v, __c)
#define stdc_rotate_right(__v, __c) __builtin_stdc_rotate_right(__v, __c)

#endif

#undef __STDBIT_FUNCTION

#endif /* __STDBIT_H */
