//===- Version.h - Tsuki Version Number -------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Defines version macros and version-related utility functions
/// for Tsuki.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_BASIC_VERSION_H
#define LLVM_TSUKI_BASIC_VERSION_H

#include "tsuki/Basic/Version.inc"
#include "llvm/ADT/StringRef.h"

namespace tsuki {
  /// Retrieves the repository path (e.g., Subversion path) that
  /// identifies the particular Tsuki branch, tag, or trunk from which this
  /// Tsuki was built.
  std::string getTsukiRepositoryPath();

  /// Retrieves the repository path from which LLVM was built.
  ///
  /// This supports LLVM residing in a separate repository from tsuki.
  std::string getLLVMRepositoryPath();

  /// Retrieves the repository revision number (or identifier) from which
  /// this Tsuki was built.
  std::string getTsukiRevision();

  /// Retrieves the repository revision number (or identifier) from which
  /// LLVM was built.
  ///
  /// If Tsuki and LLVM are in the same repository, this returns the same
  /// string as getTsukiRevision.
  std::string getLLVMRevision();

  /// Retrieves the Tsuki vendor tag.
  std::string getTsukiVendor();

  /// Retrieves the full repository version that is an amalgamation of
  /// the information in getTsukiRepositoryPath() and getTsukiRevision().
  std::string getTsukiFullRepositoryVersion();

  /// Retrieves a string representing the complete tsuki version,
  /// which includes the tsuki version number, the repository version,
  /// and the vendor tag.
  std::string getTsukiFullVersion();

  /// Like getTsukiFullVersion(), but with a custom tool name.
  std::string getTsukiToolFullVersion(llvm::StringRef ToolName);

  /// Retrieves a string representing the complete tsuki version suitable
  /// for use in the CPP __VERSION__ macro, which includes the tsuki version
  /// number, the repository version, and the vendor tag.
  std::string getTsukiFullCPPVersion();
}

#endif // LLVM_TSUKI_BASIC_VERSION_H
