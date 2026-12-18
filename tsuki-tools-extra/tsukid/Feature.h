//===--- Feature.h - Compile-time configuration ------------------*-C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
// This file is not named "Features.h" because of a conflict with libstdc++:
// https://github.com/tsukid/tsukid/issues/835
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKID_FEATURE_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKID_FEATURE_H
#include <string>

// Export constants like TSUKID_BUILD_XPC
#include "Features.inc"

namespace tsuki {
namespace tsukid {

// Returns a version string for tsukid, e.g. "tsukid 10.0.0"
std::string versionString();

// Returns the platform triple for tsukid, e.g. "x86_64-pc-linux-gnu"
// May include both the host and target triple if they differ.
std::string platformString();

// Returns a string describing the compile-time configuration.
// e.g. mac+debug+asan+grpc
std::string featureString();

} // namespace tsukid
} // namespace tsuki

#endif
