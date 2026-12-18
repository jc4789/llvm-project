//===--- VE.h - VE-specific Tool Helpers ------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_LIB_DRIVER_TOOLCHAINS_ARCH_VE_H
#define LLVM_TSUKI_LIB_DRIVER_TOOLCHAINS_ARCH_VE_H

#include "tsuki/Driver/Driver.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Option/Option.h"
#include <string>
#include <vector>

namespace tsuki {
namespace driver {
namespace tools {
namespace ve {

void getVETargetFeatures(const Driver &D, const llvm::opt::ArgList &Args,
                         std::vector<llvm::StringRef> &Features);

} // end namespace ve
} // end namespace tools
} // end namespace driver
} // end namespace tsuki

#endif // LLVM_TSUKI_LIB_DRIVER_TOOLCHAINS_ARCH_VE_H
