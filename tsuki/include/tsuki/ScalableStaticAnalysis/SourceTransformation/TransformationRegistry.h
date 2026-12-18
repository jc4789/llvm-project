//===- TransformationRegistry.h ---------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Registry for Transformations, and some helper functions.
// To register a transformation, insert this code:
//
//   namespace tsuki::ssaf {
//   // NOLINTNEXTLINE(misc-use-internal-linkage)
//   volatile int MyTransformationAnchorSource = 0;
//   } // namespace tsuki::ssaf
//   static TransformationRegistry::Add<MyTransformation>
//     X("MyTransformation", "My awesome transformation");
//
// For a statically-linked transformation also extend the `AnchorSources`
// list in
// tsuki/include/tsuki/ScalableStaticAnalysis/SSAFBuiltinForceLinker.h
// (plugin-loaded transformations do not need an anchor — the dynamic loader
// runs every global ctor on load).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_SCALABLESTATICANALYSIS_SOURCETRANSFORMATION_TRANSFORMATIONREGISTRY_H
#define LLVM_TSUKI_SCALABLESTATICANALYSIS_SOURCETRANSFORMATION_TRANSFORMATIONREGISTRY_H

#include "tsuki/ScalableStaticAnalysis/Core/WholeProgramAnalysis/WPASuite.h"
#include "tsuki/ScalableStaticAnalysis/SourceTransformation/SourceEditEmitter.h"
#include "tsuki/ScalableStaticAnalysis/SourceTransformation/Transformation.h"
#include "tsuki/ScalableStaticAnalysis/SourceTransformation/TransformationReportEmitter.h"
#include "tsuki/Support/Compiler.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Registry.h"
#include "llvm/Support/raw_ostream.h"
#include <memory>

namespace tsuki::ssaf {

/// Check if a Transformation was registered with a given name.
bool isTransformationRegistered(llvm::StringRef Name);

/// Try to instantiate a Transformation with a given name.
/// This might return null if the construction of the desired Transformation
/// failed.
/// It's a fatal error if there is no transformation registered with the name.
std::unique_ptr<Transformation>
makeTransformation(llvm::StringRef Name, const WPASuite &Suite,
                   SourceEditEmitter &Edits,
                   TransformationReportEmitter &Report);

/// Print the list of available Transformations.
void printAvailableTransformations(llvm::raw_ostream &OS);

// Registry for adding new Transformation implementations.
using TransformationRegistry =
    llvm::Registry<Transformation, const WPASuite &, SourceEditEmitter &,
                   TransformationReportEmitter &>;

} // namespace tsuki::ssaf

LLVM_DECLARE_REGISTRY_EX(TSUKI_ABI_EXPORT, tsuki::ssaf::TransformationRegistry)

#endif // LLVM_TSUKI_SCALABLESTATICANALYSIS_SOURCETRANSFORMATION_TRANSFORMATIONREGISTRY_H
