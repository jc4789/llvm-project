//===- Uefi.h ---------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_UEFI_H
#define LLD_NOS_UEFI_H

namespace lld::nos {

/// 届く塊を決めた後に、UEFI のアプリケーション（--kind=uefi、docs/nos.md の 8 章）を PE32+ で書く。
void writeUefi();

} // namespace lld::nos

#endif
