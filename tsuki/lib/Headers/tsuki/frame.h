/*===---- tsuki/frame.h - 書いた関数と、その枠（スタックの枠）の物 --------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-FileCopyrightText: Nocturne contributors
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * どれもマクロで、書いた関数とその枠を指す（関数に包むと、包んだ関数の物になる）。
 */

#ifndef __TSUKI_FRAME_H
#define __TSUKI_FRAME_H

/* 書いた関数の名前と型（名前空間、クラス、テンプレートの引数を含む）を書いた文字列。__func__ は名前だけ。 */
#define tsuki_function_signature __PRETTY_FUNCTION__

/* __level 段上の呼び出しの戻り先（0 は書いた関数の戻り先）。1 以上は、枠のポインターを持つ関数の連なりの上で読む。 */
#define tsuki_return_address(__level) __builtin_return_address(__level)

/* __level 段上の関数の枠の番地（0 は書いた関数の枠）。 */
#define tsuki_frame_address(__level) __builtin_frame_address(__level)

/* 書いたところのスタックのポインターの値（スタックの残りを測る時に）。 */
#define tsuki_stack_address() __builtin_stack_address()

/* 書いた関数の枠に __bytes byte を取る（揃えは max_align_t）。関数から戻ると無くなる。頁は低い番地へ順に触る。 */
#define tsuki_stack_allocate(__bytes) __builtin_alloca(__bytes)

/* 呼ばれた側が保つレジスターの値を、書いた関数の枠に写す（枠を走査してポインターを探す前に）。 */
#define tsuki_spill_registers() __builtin_unwind_init()

#endif /* __TSUKI_FRAME_H */
