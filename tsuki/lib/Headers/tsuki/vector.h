/*===---- tsuki/vector.h - ベクターの演算 -----------------------------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-FileCopyrightText: Nocturne contributors
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * ベクターの型は [[tsuki::vector(N)]]（要素が N 個。typedef float [[tsuki::vector(8)]] f8; の f8 は __m256 と同じ型）。
 * 演算子（+ - * / & | ^ ~ << >> と比べ）は要素ごとに働く。ここにあるのは、演算子に無い演算で、どれもマクロ。
 *   tsuki_lanes_<名>：要素ごとの演算（スカラーも受ける）。
 *   tsuki_reduce_<名>：要素を一つの値にまとめる。
 *   tsuki_masked_<名>：印の付いた要素だけを読み書きする。
 */

#ifndef __TSUKI_VECTOR_H
#define __TSUKI_VECTOR_H

/* 二つのベクターの要素から、添字の並びの順に新しいベクターを作る（添字は定数。-1 は値を問わない）。 */
#define tsuki_shuffle(...) __builtin_shufflevector(__VA_ARGS__)

/* tsuki_convert(ベクター, 型)：ベクターの要素を、同じ要素の数のベクターの型へ一つずつ変える。 */
#define tsuki_convert(...) __builtin_convertvector(__VA_ARGS__)

/* ベクターの型（か値）の要素の数。 */
#define tsuki_lane_count(...) __builtin_vectorelements(__VA_ARGS__)

/* 記憶を経ない（キャッシュに残さない）書き込み（tsuki_nontemporal_store(値, ポインター)）と読み出し。 */
#define tsuki_nontemporal_store(...) __builtin_nontemporal_store(__VA_ARGS__)
#define tsuki_nontemporal_load(...) __builtin_nontemporal_load(__VA_ARGS__)

/* 要素ごとの演算。 */
#define tsuki_lanes_abs(...) __builtin_elementwise_abs(__VA_ARGS__)
#define tsuki_lanes_acos(...) __builtin_elementwise_acos(__VA_ARGS__)
#define tsuki_lanes_add_sat(...) __builtin_elementwise_add_sat(__VA_ARGS__)
#define tsuki_lanes_asin(...) __builtin_elementwise_asin(__VA_ARGS__)
#define tsuki_lanes_atan(...) __builtin_elementwise_atan(__VA_ARGS__)
#define tsuki_lanes_atan2(...) __builtin_elementwise_atan2(__VA_ARGS__)
#define tsuki_lanes_bitreverse(...) __builtin_elementwise_bitreverse(__VA_ARGS__)
#define tsuki_lanes_canonicalize(...) __builtin_elementwise_canonicalize(__VA_ARGS__)
#define tsuki_lanes_ceil(...) __builtin_elementwise_ceil(__VA_ARGS__)
#define tsuki_lanes_clmul(...) __builtin_elementwise_clmul(__VA_ARGS__)
#define tsuki_lanes_clzg(...) __builtin_elementwise_clzg(__VA_ARGS__)
#define tsuki_lanes_copysign(...) __builtin_elementwise_copysign(__VA_ARGS__)
#define tsuki_lanes_cos(...) __builtin_elementwise_cos(__VA_ARGS__)
#define tsuki_lanes_cosh(...) __builtin_elementwise_cosh(__VA_ARGS__)
#define tsuki_lanes_ctzg(...) __builtin_elementwise_ctzg(__VA_ARGS__)
#define tsuki_lanes_exp(...) __builtin_elementwise_exp(__VA_ARGS__)
#define tsuki_lanes_exp10(...) __builtin_elementwise_exp10(__VA_ARGS__)
#define tsuki_lanes_exp2(...) __builtin_elementwise_exp2(__VA_ARGS__)
#define tsuki_lanes_floor(...) __builtin_elementwise_floor(__VA_ARGS__)
#define tsuki_lanes_fma(...) __builtin_elementwise_fma(__VA_ARGS__)
#define tsuki_lanes_fmod(...) __builtin_elementwise_fmod(__VA_ARGS__)
#define tsuki_lanes_fshl(...) __builtin_elementwise_fshl(__VA_ARGS__)
#define tsuki_lanes_fshr(...) __builtin_elementwise_fshr(__VA_ARGS__)
#define tsuki_lanes_ldexp(...) __builtin_elementwise_ldexp(__VA_ARGS__)
#define tsuki_lanes_log(...) __builtin_elementwise_log(__VA_ARGS__)
#define tsuki_lanes_log10(...) __builtin_elementwise_log10(__VA_ARGS__)
#define tsuki_lanes_log2(...) __builtin_elementwise_log2(__VA_ARGS__)
#define tsuki_lanes_max(...) __builtin_elementwise_max(__VA_ARGS__)
#define tsuki_lanes_maximum(...) __builtin_elementwise_maximum(__VA_ARGS__)
#define tsuki_lanes_maximumnum(...) __builtin_elementwise_maximumnum(__VA_ARGS__)
#define tsuki_lanes_maxnum(...) __builtin_elementwise_maxnum(__VA_ARGS__)
#define tsuki_lanes_min(...) __builtin_elementwise_min(__VA_ARGS__)
#define tsuki_lanes_minimum(...) __builtin_elementwise_minimum(__VA_ARGS__)
#define tsuki_lanes_minimumnum(...) __builtin_elementwise_minimumnum(__VA_ARGS__)
#define tsuki_lanes_minnum(...) __builtin_elementwise_minnum(__VA_ARGS__)
#define tsuki_lanes_nearbyint(...) __builtin_elementwise_nearbyint(__VA_ARGS__)
#define tsuki_lanes_pdep(...) __builtin_elementwise_pdep(__VA_ARGS__)
#define tsuki_lanes_pext(...) __builtin_elementwise_pext(__VA_ARGS__)
#define tsuki_lanes_popcount(...) __builtin_elementwise_popcount(__VA_ARGS__)
#define tsuki_lanes_pow(...) __builtin_elementwise_pow(__VA_ARGS__)
#define tsuki_lanes_rint(...) __builtin_elementwise_rint(__VA_ARGS__)
#define tsuki_lanes_round(...) __builtin_elementwise_round(__VA_ARGS__)
#define tsuki_lanes_roundeven(...) __builtin_elementwise_roundeven(__VA_ARGS__)
#define tsuki_lanes_sin(...) __builtin_elementwise_sin(__VA_ARGS__)
#define tsuki_lanes_sinh(...) __builtin_elementwise_sinh(__VA_ARGS__)
#define tsuki_lanes_sqrt(...) __builtin_elementwise_sqrt(__VA_ARGS__)
#define tsuki_lanes_sub_sat(...) __builtin_elementwise_sub_sat(__VA_ARGS__)
#define tsuki_lanes_tan(...) __builtin_elementwise_tan(__VA_ARGS__)
#define tsuki_lanes_tanh(...) __builtin_elementwise_tanh(__VA_ARGS__)
#define tsuki_lanes_trunc(...) __builtin_elementwise_trunc(__VA_ARGS__)

/* 要素を一つの値にまとめる。 */
#define tsuki_reduce_add(...) __builtin_reduce_add(__VA_ARGS__)
#define tsuki_reduce_and(...) __builtin_reduce_and(__VA_ARGS__)
#define tsuki_reduce_assoc_fadd(...) __builtin_reduce_assoc_fadd(__VA_ARGS__)
#define tsuki_reduce_in_order_fadd(...) __builtin_reduce_in_order_fadd(__VA_ARGS__)
#define tsuki_reduce_max(...) __builtin_reduce_max(__VA_ARGS__)
#define tsuki_reduce_maximum(...) __builtin_reduce_maximum(__VA_ARGS__)
#define tsuki_reduce_min(...) __builtin_reduce_min(__VA_ARGS__)
#define tsuki_reduce_minimum(...) __builtin_reduce_minimum(__VA_ARGS__)
#define tsuki_reduce_mul(...) __builtin_reduce_mul(__VA_ARGS__)
#define tsuki_reduce_or(...) __builtin_reduce_or(__VA_ARGS__)
#define tsuki_reduce_xor(...) __builtin_reduce_xor(__VA_ARGS__)

/* 印の付いた要素だけを読み書きする。 */
#define tsuki_masked_compress_store(...) __builtin_masked_compress_store(__VA_ARGS__)
#define tsuki_masked_expand_load(...) __builtin_masked_expand_load(__VA_ARGS__)
#define tsuki_masked_gather(...) __builtin_masked_gather(__VA_ARGS__)
#define tsuki_masked_load(...) __builtin_masked_load(__VA_ARGS__)
#define tsuki_masked_scatter(...) __builtin_masked_scatter(__VA_ARGS__)
#define tsuki_masked_store(...) __builtin_masked_store(__VA_ARGS__)

#endif /* __TSUKI_VECTOR_H */
