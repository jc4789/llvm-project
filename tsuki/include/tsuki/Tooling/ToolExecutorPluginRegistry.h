//===- ToolExecutorPluginRegistry.h -----------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLING_TOOLEXECUTORPLUGINREGISTRY_H
#define LLVM_TSUKI_TOOLING_TOOLEXECUTORPLUGINREGISTRY_H

#include "tsuki/Support/Compiler.h"
#include "tsuki/Tooling/Execution.h"
#include "llvm/Support/Registry.h"

namespace tsuki {
namespace tooling {

using ToolExecutorPluginRegistry = llvm::Registry<ToolExecutorPlugin>;

} // namespace tooling
} // namespace tsuki

namespace llvm {
extern template class TSUKI_TEMPLATE_ABI
    Registry<tsuki::tooling::ToolExecutorPlugin>;
} // namespace llvm

#endif // LLVM_TSUKI_TOOLING_TOOLEXECUTORPLUGINREGISTRY_H
