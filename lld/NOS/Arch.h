//===- Arch.h ---------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// リンカーが知る、アーキテクチャーごとの事実。リンカーのほかの所は、アーキテクチャーの名前を比べるだけで、ここを引く。
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_ARCH_H
#define LLD_NOS_ARCH_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"
#include <cstdint>

namespace lld::nos {

struct Arch {
  /// docs/nos.md の 3.11 の名前。
  llvm::StringRef name;
  /// 基のページの大きさ。領域の揃えは、これ以上にする（docs/nos.md の 3.2）。
  uint64_t pageBytes;
  /// 大きなページの大きさ（昇順）。この大きさ以上の領域を、その大きさに揃える。
  llvm::ArrayRef<uint64_t> largePageBytes;
  /// CODE の塊の間を埋める byte（届いても止まる命令）。
  uint8_t codeFill;
  /// --kind=uefi の PE32+ の Machine。
  uint16_t peMachine;
  /// 巻き戻しの戻し方の、保たれるレジスターの語の数（docs/nocturne-native-abi.md の §0）。
  uint64_t unwindSaved;
};

/// 名前でアーキテクチャーを引く。リンカーが知らない名前は nullptr。
const Arch *findArch(llvm::StringRef name);

} // namespace lld::nos

#endif
