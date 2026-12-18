//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// This file contains general utility functions and helpers used across the
/// tsuki-doc tool, including string manipulation and path handling. It
/// provides lightweight utilities that do not depend on the core tsuki-doc
/// data model.
///
//===----------------------------------------------------------------------===//
#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_DOC_SUPPORT_UTILS_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_DOC_SUPPORT_UTILS_H

#include "../Representation.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringRef.h"

/// Appends \p Path to \p Base and returns the appended path.
llvm::SmallString<128> appendPathNative(llvm::StringRef Base,
                                        llvm::StringRef Path);

/// Appends \p Path to \p Base and returns the appended path in posix style.
llvm::SmallString<128> appendPathPosix(llvm::StringRef Base,
                                       llvm::StringRef Path);

void getHtmlFiles(llvm::StringRef AssetsPath,
                  tsuki::doc::TsukiDocContext &CDCtx);

void getMdFiles(llvm::StringRef AssetsPath, tsuki::doc::TsukiDocContext &CDCtx);

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_DOC_SUPPORT_UTILS_H
