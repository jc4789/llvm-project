//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 前向きの CFI の関数の型の識別子（Nocturne の docs/nocturne-native-abi.md の
// §0「前向きの CFI」）。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TRANSFORMS_UTILS_KCFIHASH_H
#define LLVM_TRANSFORMS_UTILS_KCFIHASH_H

#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Compiler.h"
#include <cstdint>

namespace llvm {

class Module;

/// モジュールの関数が前向きの CFI（関数の頭の識別子と、間接の呼び出しの前の照合）を
/// 持つか。Nocturne のターゲットでは常に持ち、ほかのターゲットではモジュールの印
/// "kcfi" で決まる。
LLVM_ABI bool hasForwardCFI(const Module &M);

/// 関数の型の文字列 TypeString（`N!` の符号化の `f(` 引数 `)` 修飾 `->` 結果）の
/// 識別子。BLAKE3-256 の先頭の 8 byte をリトルエンディアンで読んだ値で、0 か
/// 2^63（2 の補数が自分と同じ値）なら bit 0 を反転する。
LLVM_ABI uint64_t getKCFITypeID(StringRef TypeString);

/// 引数も結果も無い関数の型の文字列。コンパイラーが作り、表（構築子と破棄子）から
/// 呼ばれる関数の型である。
inline constexpr StringLiteral KCFINullaryFunctionType = "f()->void";

/// ポインター一つを受けて結果の無い関数の型の文字列（`void(void *)`）。
inline constexpr StringLiteral KCFIPointerFunctionType = "f(*void)->void";

} // end namespace llvm

#endif // LLVM_TRANSFORMS_UTILS_KCFIHASH_H
