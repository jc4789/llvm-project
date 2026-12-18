//===- FrontendPluginRegistry.h ---------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Pluggable Frontend Action Interface
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_FRONTEND_FRONTENDPLUGINREGISTRY_H
#define LLVM_TSUKI_FRONTEND_FRONTENDPLUGINREGISTRY_H

#include "tsuki/Frontend/FrontendAction.h"
#include "tsuki/Support/Compiler.h"
#include "llvm/Support/Registry.h"

namespace tsuki {

/// The frontend plugin registry.
using FrontendPluginRegistry = llvm::Registry<PluginASTAction>;

} // namespace tsuki

namespace llvm {
extern template class TSUKI_TEMPLATE_ABI Registry<tsuki::PluginASTAction>;
} // namespace llvm

#endif // LLVM_TSUKI_FRONTEND_FRONTENDPLUGINREGISTRY_H
