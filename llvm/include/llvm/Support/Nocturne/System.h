//===-- llvm/Support/Nocturne/System.h - OS のノード ------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_SUPPORT_NOCTURNE_SYSTEM_H
#define LLVM_SUPPORT_NOCTURNE_SYSTEM_H

#include <string>

namespace llvm {
namespace sys {
namespace nocturne {

/// 起動の時に渡された、OS のノードの完全なパス。読めなければ空。
std::string getSystemPath();

} // namespace nocturne
} // namespace sys
} // namespace llvm

#endif
