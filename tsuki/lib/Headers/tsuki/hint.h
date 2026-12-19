/*===---- tsuki/hint.h - 最適化の手がかりと、プログラムを止める物 ----------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-FileCopyrightText: Nocturne contributors
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * 文の手がかりは [[likely]]・[[unlikely]]（C と C++）、C++ の前提は [[assume(式)]]、C のポインターの別名の無さは restrict。
 * ここにあるのは、式の中の手がかりと、C の前提と、先読みと、C++ の restrict と、止める物。どれもマクロで、書いた所でコンパイラーの
 * 演算になる。
 */

#ifndef __TSUKI_HINT_H
#define __TSUKI_HINT_H

/* 条件の式がおそらく真（偽）である。値は条件の真偽（bool）。 */
#define tsuki_likely(...) ((bool)__builtin_expect(!!(__VA_ARGS__), 1))
#define tsuki_unlikely(...) ((bool)__builtin_expect(!!(__VA_ARGS__), 0))

/* 条件の値を予測できない（分岐より選ぶ命令が向く）。値は条件の値。 */
#define tsuki_unpredictable(...) __builtin_unpredictable(__VA_ARGS__)

/* 条件が真であることを前提にしてよい。偽なら動作は未定義。 */
#define tsuki_assume(...) __builtin_assume(__VA_ARGS__)

/* tsuki_assume_aligned(ポインター, 揃え)：ポインターが揃えの byte 数に揃っていることを前提にしてよい。値はそのポインター。 */
#define tsuki_assume_aligned(...) __builtin_assume_aligned(__VA_ARGS__)

/* tsuki_prefetch(番地[, 書くか, 局所性])：番地を含む行をキャッシュに読んでおく。書くかは 0（読む）か 1（書く）、局所性は
 * 0（使い捨て）から 3（何度も使う）の定数で、省くと 0 と 3。 */
#define tsuki_prefetch(...) __builtin_prefetch(__VA_ARGS__)

/* C++ のポインターの型の修飾子で、意味は C の restrict（C23 の 6.7.4.2）：その修飾子の付いたポインターを通して変える
 * 物には、そのポインターを通してだけ触れる。C では restrict と書く。 */
#define tsuki_restrict __restrict

/* プログラムを止める。tsuki_trap は戻らない（不正な命令）。tsuki_debug_trap はデバッガーに止まり、続けられる。 */
#define tsuki_trap() __builtin_trap()
#define tsuki_debug_trap() __builtin_debugtrap()

#endif /* __TSUKI_HINT_H */
