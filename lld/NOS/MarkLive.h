//===- MarkLive.h -----------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_MARK_LIVE_H
#define LLD_NOS_MARK_LIVE_H

namespace lld::nos {

struct Partition;

/// p の、届く塊と翻訳単位を決める。使われる参照の解けない名前は、ここで誤りにする。
void markLive(Partition &p);

} // namespace lld::nos

#endif
