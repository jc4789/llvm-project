//===- MarkLive.h -----------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_MARKLIVE_H
#define LLD_NOS_MARKLIVE_H

namespace lld::nos {

// Perform chunk-level dead-stripping starting from roots (entry, init, fini,
// exports, metadata chunks, and KEEP constructors) per docs/nos.md §5.1 & §5.5.
void markLive();

} // namespace lld::nos

#endif
