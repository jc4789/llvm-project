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

// Emit a PE32+ UEFI application (--kind=uefi, EFI_APPLICATION subsystem 10,
// docs/nos.md §8).
void writeUefiImage();

} // namespace lld::nos

#endif
