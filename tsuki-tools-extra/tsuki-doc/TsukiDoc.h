//===-- TsukiDoc.h - TsukiDoc -----------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file exposes a method to create the FrontendActionFactory for the
// tsuki-doc tool. The factory runs the tsuki-doc mapper on a given set of
// source code files, storing the results key-value pairs in its
// ExecutionContext.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_DOC_TSUKIDOC_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_DOC_TSUKIDOC_H

#include "Representation.h"
#include "tsuki/Tooling/Tooling.h"

namespace tsuki {
namespace doc {

std::unique_ptr<tooling::FrontendActionFactory>
newMapperActionFactory(TsukiDocContext CDCtx);

} // namespace doc
} // namespace tsuki

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_DOC_TSUKIDOC_H
