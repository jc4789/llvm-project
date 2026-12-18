//==-- handle_cxx.h - Helper function for Tsuki fuzzers --------------------==//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Defines HandleCXX for use by the Tsuki fuzzers.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_TSUKI_FUZZER_HANDLE_CXX_HANDLECXX_H
#define LLVM_TSUKI_TOOLS_TSUKI_FUZZER_HANDLE_CXX_HANDLECXX_H

#include <string>
#include <vector>

namespace tsuki_fuzzer {
void HandleCXX(const std::string &S,
               const char *FileName,
               const std::vector<const char *> &ExtraArgs);
} // namespace tsuki_fuzzer

#endif
