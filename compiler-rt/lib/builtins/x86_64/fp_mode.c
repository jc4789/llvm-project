//===----- lib/x86_64/fp_mode.c - Floating-point mode utilities --*- C -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Nocturne の丸めの向きと不正確の例外。浮動小数の演算はベクターの
// レジスターで行い、x87 を使わない（Nocturne の docs/nocturne-native-abi.md の
// §0「型の幅」）ので、MXCSR を見る。
//
//===----------------------------------------------------------------------===//

#include "../fp_mode.h"
#include <immintrin.h>

// MXCSR の丸めの制御（RC）は bit 14〜13 で、符号化は x87 と同じ（SDM vol. 1 の
// 10.2.3 と表 4-9）。
#define MXCSR_RC_SHIFT 13
#define MXCSR_RC_MASK 0x3
#define MXCSR_RC_TONEAREST 0x0
#define MXCSR_RC_DOWNWARD 0x1
#define MXCSR_RC_UPWARD 0x2
#define MXCSR_RC_TOWARDZERO 0x3

CRT_FE_ROUND_MODE __fe_getround(void) {
  switch ((_mm_getcsr() >> MXCSR_RC_SHIFT) & MXCSR_RC_MASK) {
  case MXCSR_RC_DOWNWARD:
    return CRT_FE_DOWNWARD;
  case MXCSR_RC_UPWARD:
    return CRT_FE_UPWARD;
  case MXCSR_RC_TOWARDZERO:
    return CRT_FE_TOWARDZERO;
  default:
    return CRT_FE_TONEAREST;
  }
}

// 割り切れない除算をベクターのレジスターで行い、MXCSR の不正確の旗（PE）を
// 立てる。volatile は、コンパイラーが除算を前もって計算しないようにする。
int __fe_raise_inexact(void) {
  volatile float f = 1.0f, g = 3.0f;
  f = f / g;
  return 0;
}
