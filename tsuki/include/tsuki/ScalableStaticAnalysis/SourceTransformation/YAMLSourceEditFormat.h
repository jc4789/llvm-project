//===- YAMLSourceEditFormat.h -----------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Built-in YAML source-edit writer. The on-disk layout is the existing
// `tsuki::tooling::TranslationUnitReplacements` YAML schema, byte-for-byte
// consumable by `tsuki-apply-replacements`.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_SCALABLESTATICANALYSIS_SOURCETRANSFORMATION_YAMLSOURCEEDITFORMAT_H
#define LLVM_TSUKI_SCALABLESTATICANALYSIS_SOURCETRANSFORMATION_YAMLSOURCEEDITFORMAT_H

#include "tsuki/Tooling/Core/Replacement.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Error.h"

namespace tsuki::ssaf {

/// Writes \p Doc to \p Path as a YAML document compatible with
/// `tsuki-apply-replacements`.
llvm::Error
writeYAMLSourceEdits(const tsuki::tooling::TranslationUnitReplacements &Doc,
                     llvm::StringRef Path);

} // namespace tsuki::ssaf

#endif // LLVM_TSUKI_SCALABLESTATICANALYSIS_SOURCETRANSFORMATION_YAMLSOURCEEDITFORMAT_H
