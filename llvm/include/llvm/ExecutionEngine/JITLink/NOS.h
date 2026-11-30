//===--------- NOS.h - Generic JIT link functions for .NOS ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Generic JITLink functions and section conventions for Nocturne .NOBJ files.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_EXECUTIONENGINE_JITLINK_NOS_H
#define LLVM_EXECUTIONENGINE_JITLINK_NOS_H

#include "llvm/ADT/StringRef.h"
#include "llvm/ExecutionEngine/JITLink/JITLink.h"
#include "llvm/Support/Compiler.h"
#include <cstdint>
#include <optional>

namespace llvm {

namespace object {
class NOSObjectFile;
} // namespace object

namespace jitlink {

/// Canonical LinkGraph section names for .NOBJ chunks (non-C-identifiers so
/// they cannot collide with named array sections).
inline constexpr StringRef NOSCodeSectionName = "$__NOS_CODE";
inline constexpr StringRef NOSConstantSectionName = "$__NOS_CONSTANT";
inline constexpr StringRef NOSDataSectionName = "$__NOS_DATA";
inline constexpr StringRef NOSZeroSectionName = "$__NOS_ZERO";
inline constexpr StringRef NOSThreadDataSectionName = "$__NOS_THREAD_DATA";
inline constexpr StringRef NOSConstructorsSectionName = "$__NOS_CONSTRUCTORS";
inline constexpr StringRef NOSUnwindSectionName = "$__NOS_UNWIND";
inline constexpr StringRef NOSThreadIndexSectionName = "$__NOS_THREAD_INDEX";

/// Synthetic symbol names used for image-header and thread-index relocations.
inline constexpr StringRef NOSImageHeaderSymbolName = "$__NOS_IMAGE_HEADER";
inline constexpr StringRef NOSThreadIndexSymbolName = "$__NOS_THREAD_INDEX_WORD";

/// Describes a .NOS constructor section in a LinkGraph.
struct NOSStructorSection {
  bool IsInit = true;
};

/// Returns descriptor if SectionName is a .NOS constructor section.
inline std::optional<NOSStructorSection>
getNOSStructorSection(StringRef SectionName) {
  if (SectionName == NOSConstructorsSectionName)
    return NOSStructorSection{/*IsInit=*/true};
  return std::nullopt;
}

/// Returns the JITLink symbol scope for a symbol in a .NOBJ object file.
LLVM_ABI Scope getNOSSymbolScope(const object::NOSObjectFile &Obj,
                                 uint64_t SymIndex);

/// Create a LinkGraph from a .NOBJ relocatable object.
///
/// Note: The graph does not take ownership of the underlying buffer, nor copy
/// its contents. The caller is responsible for ensuring that the object buffer
/// outlives the graph.
LLVM_ABI Expected<std::unique_ptr<LinkGraph>>
createLinkGraphFromNOSObject(MemoryBufferRef ObjectBuffer,
                             std::shared_ptr<orc::SymbolStringPool> SSP);

/// Link the given .NOS LinkGraph.
LLVM_ABI void link_NOS(std::unique_ptr<LinkGraph> G,
                       std::unique_ptr<JITLinkContext> Ctx);

} // end namespace jitlink
} // end namespace llvm

#endif // LLVM_EXECUTIONENGINE_JITLINK_NOS_H
