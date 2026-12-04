//===- Partial.h ------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_PARTIAL_H
#define LLD_NOS_PARTIAL_H

namespace lld::nos {

/// 名前を解いた後に、全部の入力を一つの .NOBJ（--kind=object、docs/nos.md の 5.5）に書く。
void writeObject();

} // namespace lld::nos

#endif
