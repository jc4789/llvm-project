//===- DiagnosticBuilderWrappers.h -----------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
/// Diagnostic wrappers for TextAPI types for error reporting.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_INSTALLAPI_DIAGNOSTICBUILDER_WRAPPER_H
#define LLVM_TSUKI_INSTALLAPI_DIAGNOSTICBUILDER_WRAPPER_H

#include "tsuki/Basic/Diagnostic.h"
#include "tsuki/InstallAPI/DylibVerifier.h"
#include "llvm/TextAPI/Architecture.h"
#include "llvm/TextAPI/ArchitectureSet.h"
#include "llvm/TextAPI/InterfaceFile.h"
#include "llvm/TextAPI/Platform.h"

namespace llvm {
namespace MachO {

const tsuki::DiagnosticBuilder &operator<<(const tsuki::DiagnosticBuilder &DB,
                                           const PlatformType &Platform);

const tsuki::DiagnosticBuilder &operator<<(const tsuki::DiagnosticBuilder &DB,
                                           const PlatformVersionSet &Platforms);

const tsuki::DiagnosticBuilder &operator<<(const tsuki::DiagnosticBuilder &DB,
                                           const Architecture &Arch);

const tsuki::DiagnosticBuilder &operator<<(const tsuki::DiagnosticBuilder &DB,
                                           const ArchitectureSet &ArchSet);

const tsuki::DiagnosticBuilder &operator<<(const tsuki::DiagnosticBuilder &DB,
                                           const FileType &Type);

const tsuki::DiagnosticBuilder &operator<<(const tsuki::DiagnosticBuilder &DB,
                                           const PackedVersion &Version);

const tsuki::DiagnosticBuilder &
operator<<(const tsuki::DiagnosticBuilder &DB,
           const tsuki::installapi::LibAttrs::Entry &LibAttr);

} // namespace MachO
} // namespace llvm
#endif // LLVM_TSUKI_INSTALLAPI_DIAGNOSTICBUILDER_WRAPPER_H
