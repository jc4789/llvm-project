/*===---- tsuki/bytes.h - byte と bit の並びの入れ替え ----------------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-FileCopyrightText: Nocturne contributors
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * 型を選ぶ名前で、符号なしの整数の型（uint16_t、uint32_t、_BitInt を含む）を受け、同じ型を返す。C++ の byte の入れ替えは
 * std::byteswap（<bit>）。
 */

#ifndef __TSUKI_BYTES_H
#define __TSUKI_BYTES_H

/* byte の並びを逆にする（幅は 8 の倍数）。 */
#define tsuki_byte_swap(...) __builtin_bswapg(__VA_ARGS__)

/* bit の並びを逆にする。 */
#define tsuki_bit_reverse(...) __builtin_bitreverseg(__VA_ARGS__)

#endif /* __TSUKI_BYTES_H */
