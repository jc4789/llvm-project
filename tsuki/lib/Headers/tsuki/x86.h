/*===---- tsuki/x86.h - Intel の intrinsic に無い x86-64 の命令 -------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-FileCopyrightText: Nocturne contributors
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * x86-64 の命令は、Intel の intrinsic（<immintrin.h>）で書く。ここにあるのは、それに名前の無い命令。命令の働きは
 * Intel SDM の 2 巻と AMD64 APM の 3 巻のその命令の節。特権の命令（ring 0 だけ）は、カーネルとブートローダーの物。
 */

#ifndef __TSUKI_X86_H
#define __TSUKI_X86_H

#if !defined(__x86_64__)
#error <tsuki/x86.h> は x86-64 の物
#endif

#define __TSUKI_X86 [[tsuki::always_inline]] static inline

/* 型の名前の前に置く印：その型の物は GS（FS）の base からの番地にある（mov rax, gs:[番地] で読む）。 */
#define tsuki_x86_gs [[tsuki::address_space(256)]]
#define tsuki_x86_fs [[tsuki::address_space(257)]]

/* CPUID の 4 つのレジスター。 */
struct tsuki_x86_cpuid_registers {
  __UINT32_TYPE__ eax, ebx, ecx, edx;
};

/* leaf（EAX）と subleaf（ECX）の CPUID。 */
__TSUKI_X86 struct tsuki_x86_cpuid_registers
tsuki_x86_cpuid(__UINT32_TYPE__ __leaf, __UINT32_TYPE__ __subleaf) {
  struct tsuki_x86_cpuid_registers __r;
  __asm__ volatile("cpuid"
                   : "=a"(__r.eax), "=b"(__r.ebx), "=c"(__r.ecx), "=d"(__r.edx)
                   : "a"(__leaf), "c"(__subleaf));
  return __r;
}

/* RDX:RAX（__high と __low）を __divisor で割った商。余りは *__remainder（null でなければ）。商が 64 bit に収まらない
   （__high >= __divisor）か __divisor が 0 なら #DE（DIV の節）。 */
__TSUKI_X86 __UINT64_TYPE__ tsuki_x86_divide(__UINT64_TYPE__ __high,
                                             __UINT64_TYPE__ __low,
                                             __UINT64_TYPE__ __divisor,
                                             __UINT64_TYPE__ *__remainder) {
  __UINT64_TYPE__ __quotient, __rest;
  __asm__("div %4"
          : "=a"(__quotient), "=d"(__rest)
          : "a"(__low), "d"(__high), "r"(__divisor)
          : "cc");
  if (__remainder)
    *__remainder = __rest;
  return __quotient;
}

/* GS の base から __offset byte の 64 bit の物に __value を足す（引く）。一つの命令なので、同じ CPU の割り込みと
   スレッドの切り替えの間に割れない（ほかの CPU とは原子でない）。引く方は、結果が 0 なら true。 */
__TSUKI_X86 void tsuki_x86_gs_add(__UINT64_TYPE__ __offset,
                                  __UINT64_TYPE__ __value) {
  __asm__ volatile("add qword ptr gs:[%0], %1"
                   :
                   : "ir"(__offset), "er"(__value)
                   : "memory", "cc");
}
__TSUKI_X86 bool tsuki_x86_gs_subtract(__UINT64_TYPE__ __offset,
                                       __UINT64_TYPE__ __value) {
  bool __zero;
  __asm__ volatile("sub qword ptr gs:[%1], %2"
                   : "=@ccz"(__zero)
                   : "ir"(__offset), "er"(__value)
                   : "memory");
  return __zero;
}

/* I/O の番地の読み書き（IN、OUT）。 */
__TSUKI_X86 __UINT8_TYPE__ tsuki_x86_in8(__UINT16_TYPE__ __port) {
  __UINT8_TYPE__ __v;
  __asm__ volatile("in %0, %1" : "=a"(__v) : "Nd"(__port));
  return __v;
}
__TSUKI_X86 __UINT16_TYPE__ tsuki_x86_in16(__UINT16_TYPE__ __port) {
  __UINT16_TYPE__ __v;
  __asm__ volatile("in %0, %1" : "=a"(__v) : "Nd"(__port));
  return __v;
}
__TSUKI_X86 __UINT32_TYPE__ tsuki_x86_in32(__UINT16_TYPE__ __port) {
  __UINT32_TYPE__ __v;
  __asm__ volatile("in %0, %1" : "=a"(__v) : "Nd"(__port));
  return __v;
}
__TSUKI_X86 void tsuki_x86_out8(__UINT16_TYPE__ __port, __UINT8_TYPE__ __v) {
  __asm__ volatile("out %1, %0" : : "a"(__v), "Nd"(__port));
}
__TSUKI_X86 void tsuki_x86_out16(__UINT16_TYPE__ __port, __UINT16_TYPE__ __v) {
  __asm__ volatile("out %1, %0" : : "a"(__v), "Nd"(__port));
}
__TSUKI_X86 void tsuki_x86_out32(__UINT16_TYPE__ __port, __UINT32_TYPE__ __v) {
  __asm__ volatile("out %1, %0" : : "a"(__v), "Nd"(__port));
}

/* 装置のレジスター（MMIO）の読み書き。どれもその幅の一つの MOV で、前後の記憶の読み書きと順を変えない。volatile の
   読み書きは、コンパイラーがほかの命令（引数の PUSH、演算の項）に畳みうるので、装置が一つの読み書きとして見る形にならない
   ことがある。tsuki_x86_mmio_read<幅>、tsuki_x86_mmio_write<幅>。 */
#define __TSUKI_X86_MMIO(__bits, __reg)                                        \
  __TSUKI_X86 __UINT##__bits##_TYPE__ tsuki_x86_mmio_read##__bits(             \
      const volatile void *__p) {                                              \
    __UINT##__bits##_TYPE__ __v;                                               \
    __asm__ volatile("mov %0, %1"                                              \
                     : "=" __reg(__v)                                          \
                     : "m"(*(const volatile __UINT##__bits##_TYPE__ *)__p)     \
                     : "memory");                                              \
    return __v;                                                                \
  }                                                                            \
  __TSUKI_X86 void tsuki_x86_mmio_write##__bits(volatile void *__p,            \
                                                __UINT##__bits##_TYPE__ __v) { \
    __asm__ volatile("mov %0, %1"                                              \
                     : "=m"(*(volatile __UINT##__bits##_TYPE__ *)__p)          \
                     : __reg(__v)                                              \
                     : "memory");                                              \
  }
__TSUKI_X86_MMIO(8, "q")
__TSUKI_X86_MMIO(16, "r")
__TSUKI_X86_MMIO(32, "r")
__TSUKI_X86_MMIO(64, "r")
#undef __TSUKI_X86_MMIO

/* 割り込みを切る（CLI）、入れる（STI）、次の割り込みまで止まる（HLT）。 */
__TSUKI_X86 void tsuki_x86_cli(void) { __asm__ volatile("cli" ::: "memory"); }
__TSUKI_X86 void tsuki_x86_sti(void) { __asm__ volatile("sti" ::: "memory"); }
__TSUKI_X86 void tsuki_x86_hlt(void) { __asm__ volatile("hlt" ::: "memory"); }

/* 制御レジスターとデバッグレジスターの読み書き（MOV CRn、MOV DRn）。tsuki_x86_read_<名>、tsuki_x86_write_<名>。 */
#define __TSUKI_X86_REGISTER(__name)                                           \
  __TSUKI_X86 __UINT64_TYPE__ tsuki_x86_read_##__name(void) {                  \
    __UINT64_TYPE__ __v;                                                       \
    __asm__ volatile("mov %0, " #__name : "=r"(__v) : : "memory");             \
    return __v;                                                                \
  }                                                                            \
  __TSUKI_X86 void tsuki_x86_write_##__name(__UINT64_TYPE__ __v) {             \
    __asm__ volatile("mov " #__name ", %0" : : "r"(__v) : "memory");           \
  }
__TSUKI_X86_REGISTER(cr0)
__TSUKI_X86_REGISTER(cr2)
__TSUKI_X86_REGISTER(cr3)
__TSUKI_X86_REGISTER(cr4)
__TSUKI_X86_REGISTER(cr8)
__TSUKI_X86_REGISTER(dr0)
__TSUKI_X86_REGISTER(dr1)
__TSUKI_X86_REGISTER(dr2)
__TSUKI_X86_REGISTER(dr3)
__TSUKI_X86_REGISTER(dr6)
__TSUKI_X86_REGISTER(dr7)
#undef __TSUKI_X86_REGISTER

/* セグメントレジスターのセレクターの読み書き（MOV Sreg）。tsuki_x86_read_<名>、tsuki_x86_write_<名>（cs は読むだけ）。 */
#define __TSUKI_X86_SELECTOR_READ(__name)                                      \
  __TSUKI_X86 __UINT16_TYPE__ tsuki_x86_read_##__name(void) {                  \
    __UINT16_TYPE__ __v;                                                       \
    __asm__ volatile("mov %0, " #__name : "=r"(__v));                          \
    return __v;                                                                \
  }
#define __TSUKI_X86_SELECTOR(__name)                                           \
  __TSUKI_X86_SELECTOR_READ(__name)                                            \
  __TSUKI_X86 void tsuki_x86_write_##__name(__UINT16_TYPE__ __v) {             \
    __asm__ volatile("mov " #__name ", %0" : : "r"((__UINT32_TYPE__)__v)       \
                     : "memory");                                              \
  }
__TSUKI_X86_SELECTOR_READ(cs)
__TSUKI_X86_SELECTOR(ds)
__TSUKI_X86_SELECTOR(es)
__TSUKI_X86_SELECTOR(fs)
__TSUKI_X86_SELECTOR(gs)
__TSUKI_X86_SELECTOR(ss)
#undef __TSUKI_X86_SELECTOR
#undef __TSUKI_X86_SELECTOR_READ

/* MSR の読み書き（RDMSR、WRMSR）。 */
__TSUKI_X86 __UINT64_TYPE__ tsuki_x86_rdmsr(__UINT32_TYPE__ __msr) {
  __UINT32_TYPE__ __lo, __hi;
  __asm__ volatile("rdmsr" : "=a"(__lo), "=d"(__hi) : "c"(__msr));
  return (__UINT64_TYPE__)__hi << 32 | __lo;
}
__TSUKI_X86 void tsuki_x86_wrmsr(__UINT32_TYPE__ __msr, __UINT64_TYPE__ __v) {
  __asm__ volatile("wrmsr"
                   :
                   : "c"(__msr), "a"((__UINT32_TYPE__)__v),
                     "d"((__UINT32_TYPE__)(__v >> 32))
                   : "memory");
}

/* 番地 __address の頁の訳を TLB から消す（INVLPG）。 */
__TSUKI_X86 void tsuki_x86_invlpg(const void *__address) {
  __asm__ volatile("invlpg [%0]" : : "r"(__address) : "memory");
}

/* 記述子の表のレジスターを読み込む（LGDT、LIDT：__table は 2 byte の limit とその後ろの 8 byte の base）と、タスク
   レジスターを読み込む（LTR）。 */
__TSUKI_X86 void tsuki_x86_lgdt(const void *__table) {
  __asm__ volatile("lgdt [%0]" : : "r"(__table) : "memory");
}
__TSUKI_X86 void tsuki_x86_lidt(const void *__table) {
  __asm__ volatile("lidt [%0]" : : "r"(__table) : "memory");
}
__TSUKI_X86 void tsuki_x86_ltr(__UINT16_TYPE__ __selector) {
  __asm__ volatile("ltr %0" : : "r"(__selector) : "memory");
}

/* GS の base と IA32_KERNEL_GS_BASE を入れ替える（SWAPGS）。 */
__TSUKI_X86 void tsuki_x86_swapgs(void) {
  __asm__ volatile("swapgs" ::: "memory");
}

/* __bytes byte を写す（REP MOVSB。重なる時は、上へ写すなら backward）と、埋める（REP STOSB）。 */
__TSUKI_X86 void tsuki_x86_rep_movsb(void *__to, const void *__from,
                                     __SIZE_TYPE__ __bytes) {
  __asm__ volatile("rep movsb"
                   : "+D"(__to), "+S"(__from), "+c"(__bytes)
                   :
                   : "memory");
}
__TSUKI_X86 void tsuki_x86_rep_movsb_backward(void *__to, const void *__from,
                                              __SIZE_TYPE__ __bytes) {
  if (!__bytes)
    return;
  unsigned char *__d = (unsigned char *)__to + __bytes - 1;
  const unsigned char *__s = (const unsigned char *)__from + __bytes - 1;
  __asm__ volatile("std; rep movsb; cld"
                   : "+D"(__d), "+S"(__s), "+c"(__bytes)
                   :
                   : "memory");
}
__TSUKI_X86 void tsuki_x86_rep_stosb(void *__to, unsigned char __byte,
                                     __SIZE_TYPE__ __bytes) {
  __asm__ volatile("rep stosb"
                   : "+D"(__to), "+c"(__bytes)
                   : "a"(__byte)
                   : "memory");
}

/* YMM と ZMM の上の半分を 0 にする（VZEROUPPER）。関数の本体で SIMD を使わない環境でも書ける。 */
__TSUKI_X86 void tsuki_x86_vzeroupper(void) {
  __asm__ volatile("vzeroupper" ::: "memory");
}

#undef __TSUKI_X86

#endif /* __TSUKI_X86_H */
