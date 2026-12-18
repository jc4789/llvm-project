//===--- TsukidMain.h - tsukid main function ------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKID_TOOL_TSUKIDMAIN_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKID_TOOL_TSUKIDMAIN_H

namespace tsuki {
namespace tsukid {
// tsukid main function (tsukid server loop)
int tsukidMain(int argc, char *argv[]);
} // namespace tsukid
} // namespace tsuki

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKID_TOOL_TSUKIDMAIN_H
