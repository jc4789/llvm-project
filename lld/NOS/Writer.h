//===- Writer.h -------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_WRITER_H
#define LLD_NOS_WRITER_H

namespace lld::nos {

// Lay out and write a NOS image (.NOS, .NLIB, .NDRV, .NKRN).
void writeNosImage();

} // namespace lld::nos

#endif
