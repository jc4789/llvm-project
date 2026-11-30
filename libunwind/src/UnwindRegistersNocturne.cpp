//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//
//  Nocturne の x86-64 で、スレッドのレジスターを保存する __unw_getcontext と、
//  保存したレジスターに戻って続ける __libunwind_Registers_x86_64_jumpto。
//  どちらも Nocturne の呼び方（Nocturne の docs/nocturne-native-abi.md の §0）
//  で、引数は rax に来る。保存するのは整数のレジスターと rsp と rip だけで、
//  ベクターのレジスターは呼び出しをまたいで保たれないので持たない。
//  オペランドは「書き込む先、読む元」の順（同じ §0 の「アセンブリーの書き方」）。
//
//===----------------------------------------------------------------------===//

#if defined(__nocturne__) && defined(__x86_64__)

#include "config.h"
#include "libunwind_ext.h"
#include "Registers.hpp"

// Registers_x86_64 の中の並び：rax 0、rbx 8、rcx 16、rdx 24、rdi 32、rsi 40、
// rbp 48、rsp 56、r8〜r15 64〜120、rip 128。
static_assert(_LIBUNWIND_CONTEXT_SIZE * 8 >= 136,
              "unw_context_t は rip まで入る");

/// extern "C" int __unw_getcontext(unw_context_t *thread_state);
///
/// 呼んだ所のレジスターを保存する。rsp は戻った後の値、rip は戻りのアドレス。
extern "C" _LIBUNWIND_EXPORT __attribute__((naked)) int
__unw_getcontext(unw_context_t *) {
  __asm__("mov qword ptr [rax], rax\n\t"
          "mov qword ptr [rax + 8], rbx\n\t"
          "mov qword ptr [rax + 16], rcx\n\t"
          "mov qword ptr [rax + 24], rdx\n\t"
          "mov qword ptr [rax + 32], rdi\n\t"
          "mov qword ptr [rax + 40], rsi\n\t"
          "mov qword ptr [rax + 48], rbp\n\t"
          "mov qword ptr [rax + 64], r8\n\t"
          "mov qword ptr [rax + 72], r9\n\t"
          "mov qword ptr [rax + 80], r10\n\t"
          "mov qword ptr [rax + 88], r11\n\t"
          "mov qword ptr [rax + 96], r12\n\t"
          "mov qword ptr [rax + 104], r13\n\t"
          "mov qword ptr [rax + 112], r14\n\t"
          "mov qword ptr [rax + 120], r15\n\t"
          "lea rcx, [rsp + 8]\n\t"
          "mov qword ptr [rax + 56], rcx\n\t"
          "mov rcx, qword ptr [rsp]\n\t"
          "mov qword ptr [rax + 128], rcx\n\t"
          "xor eax, eax\n\t" // UNW_ESUCCESS
          "ret");
}

_LIBUNWIND_WEAK_ALIAS(__unw_getcontext, unw_getcontext)

namespace libunwind {

/// extern "C" void __libunwind_Registers_x86_64_jumpto(Registers_x86_64 *);
///
/// 新しいスタックの下に rax と rip を置き、ほかのレジスターを戻してから、
/// rsp をそこへ切り替えて rax を取り出し、rip へ跳ぶ。跳ぶ先のアドレスを持つ
/// rcx は、呼ぶ側と呼ばれる側の間の一時の値で、着地の所に渡さない。
extern "C" __attribute__((naked)) void
__libunwind_Registers_x86_64_jumpto(Registers_x86_64 *) {
  __asm__("mov rcx, qword ptr [rax + 56]\n\t"
          "sub rcx, 16\n\t"
          "mov qword ptr [rax + 56], rcx\n\t"
          "mov rbx, qword ptr [rax]\n\t"
          "mov qword ptr [rcx], rbx\n\t"
          "mov rbx, qword ptr [rax + 128]\n\t"
          "mov qword ptr [rcx + 8], rbx\n\t"
          "mov rbx, qword ptr [rax + 8]\n\t"
          "mov rcx, qword ptr [rax + 16]\n\t"
          "mov rdx, qword ptr [rax + 24]\n\t"
          "mov rdi, qword ptr [rax + 32]\n\t"
          "mov rsi, qword ptr [rax + 40]\n\t"
          "mov rbp, qword ptr [rax + 48]\n\t"
          "mov r8, qword ptr [rax + 64]\n\t"
          "mov r9, qword ptr [rax + 72]\n\t"
          "mov r10, qword ptr [rax + 80]\n\t"
          "mov r11, qword ptr [rax + 88]\n\t"
          "mov r12, qword ptr [rax + 96]\n\t"
          "mov r13, qword ptr [rax + 104]\n\t"
          "mov r14, qword ptr [rax + 112]\n\t"
          "mov r15, qword ptr [rax + 120]\n\t"
          "mov rsp, qword ptr [rax + 56]\n\t"
          "pop rax\n\t"
          "pop rcx\n\t"
          "jmp rcx");
}

} // namespace libunwind

#endif
