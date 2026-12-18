//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
///  \file This file declares the main function for the tsuki-tidy tool.
///
///  This tool uses the Tsuki Tooling infrastructure, see
///    https://tsuki.llvm.org/docs/HowToSetupToolingForLLVM.html
///  for details on setting it up with LLVM source tree.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_TOOL_TSUKITIDYMAIN_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_TOOL_TSUKITIDYMAIN_H

namespace tsuki::tidy {

int tsukiTidyMain(int argc, const char **argv);

} // namespace tsuki::tidy

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_TOOL_TSUKITIDYMAIN_H
