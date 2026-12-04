//===- Common.h -------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_COMMON_H
#define LLD_NOS_COMMON_H

namespace lld::nos {

/// 全部のアーキテクチャーで同じ塊を組にし、Chunk::common を代表に向ける。届く塊を決めた後に呼ぶ。
void findCommonChunks();

/// スレッドごとのデータの塊を、全部まとめたか（区画の形とテンプレートが全部のアーキテクチャーで一つ）
extern bool threadsCommon;

} // namespace lld::nos

#endif
