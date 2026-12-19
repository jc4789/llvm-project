/*===---- tsuki/bytes.h - byte の写しと、byte と bit の並びの入れ替え --------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-FileCopyrightText: Nocturne contributors
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * tsuki_copy_inline は、大きさが定数の写しを、関数を呼ばずにその場の命令で行う（memcpy は呼ぶことがある。memcpy を
 * 実装するコードと、関数を呼べない所が使う）。入れ替えは型を選ぶ名前で、符号なしの整数の型（uint16_t、uint32_t、
 * _BitInt を含む）を受け、同じ型を返す。C++ の byte の入れ替えは std::byteswap（<bit>）。
 */

#ifndef __TSUKI_BYTES_H
#define __TSUKI_BYTES_H

/* tsuki_copy_inline(写し先, 写し元, byte の数)：byte の数は定数の式。写し先と写し元は重ならない。 */
#define tsuki_copy_inline(...) __builtin_memcpy_inline(__VA_ARGS__)

/* byte の並びを逆にする（幅は 8 の倍数）。 */
#define tsuki_byte_swap(...) __builtin_bswapg(__VA_ARGS__)

/* bit の並びを逆にする。 */
#define tsuki_bit_reverse(...) __builtin_bitreverseg(__VA_ARGS__)

#endif /* __TSUKI_BYTES_H */
