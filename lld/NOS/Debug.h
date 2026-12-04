//===- Debug.h --------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_DEBUG_H
#define LLD_NOS_DEBUG_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/StringRef.h"
#include <cstdint>

namespace lld::nos {

struct Chunk;

/// イメージの .NDBG（docs/nos.md の 10 章）を path に書く。オブジェクトの OBJECT_DEBUG_FUNCTIONS、OBJECT_DEBUG_LINES、
/// DEBUG_INLINES を、イメージの中の位置の表にする。debugId はイメージの DEBUG_ID、positionOf は塊の中の位置からイメージの
/// 中の位置を返す。
void writeDebugFile(llvm::StringRef path, llvm::ArrayRef<uint8_t> debugId,
                    llvm::function_ref<uint64_t(Chunk *, uint64_t)> positionOf);

} // namespace lld::nos

#endif
