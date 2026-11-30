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

// Merge multiple input .NOBJ files into one multi-TU .NOBJ (--kind=object,
// docs/nos.md §5.5).
void writePartialObject();

} // namespace lld::nos

#endif
