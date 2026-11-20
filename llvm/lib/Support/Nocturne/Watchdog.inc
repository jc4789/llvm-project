//===- Nocturne/Watchdog.inc - Nocturne Watchdog Implementation -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The watchdog bounds the time a crashing program spends printing its stack.
// Nocturne ends a faulting app itself and reports where it stopped, so there
// is nothing to bound.
//
//===----------------------------------------------------------------------===//

namespace llvm {
namespace sys {
Watchdog::Watchdog(unsigned int seconds) {}
Watchdog::~Watchdog() {}
} // namespace sys
} // namespace llvm
