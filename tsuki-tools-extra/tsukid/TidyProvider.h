//===--- TidyProvider.h - create options for running tsuki-tidy------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKID_TIDYPROVIDER_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKID_TIDYPROVIDER_H

#include "../tsuki-tidy/TsukiTidyOptions.h"
#include "support/ThreadsafeFS.h"
#include "llvm/ADT/FunctionExtras.h"
#include "llvm/ADT/StringRef.h"

namespace tsuki {
namespace tsukid {

/// A factory to modify a \ref tidy::TsukiTidyOptions.
using TidyProvider =
    llvm::unique_function<void(tidy::TsukiTidyOptions &,
                               /*Filename=*/llvm::StringRef) const>;

/// A factory to modify a \ref tidy::TsukiTidyOptions that doesn't hold any
/// state.
using TidyProviderRef = llvm::function_ref<void(tidy::TsukiTidyOptions &,
                                                /*Filename=*/llvm::StringRef)>;

TidyProvider combine(std::vector<TidyProvider> Providers);

/// Provider that just sets the defaults.
TidyProvider provideEnvironment();

/// Provider that will enable a nice set of default checks if none are
/// specified.
TidyProvider provideDefaultChecks();

/// Provider the enables a specific set of checks and warnings as errors.
TidyProvider addTidyChecks(llvm::StringRef Checks,
                           llvm::StringRef WarningsAsErrors = {});

/// Provider that will disable checks known to not work with tsukid. \p
/// ExtraBadChecks specifies any other checks that should be always
/// disabled.
TidyProvider
disableUnusableChecks(llvm::ArrayRef<std::string> ExtraBadChecks = {});

/// Provider that searches for .tsuki-tidy configuration files in the directory
/// tree.
TidyProvider provideTsukiTidyFiles(ThreadsafeFS &);

// Provider that uses tsukid configuration files.
TidyProvider provideTsukidConfig();

tidy::TsukiTidyOptions getTidyOptionsForFile(TidyProviderRef Provider,
                                             llvm::StringRef Filename);

/// Returns if \p Check is a registered tsuki-tidy check
/// \pre \p must not be empty, must not contain '*' or ',' or start with '-'.
bool isRegisteredTidyCheck(llvm::StringRef Check);

/// Returns if \p Check is known-fast, known-slow, or its speed is unknown.
/// By default, only fast checks will run in tsukid.
std::optional<bool> isFastTidyCheck(llvm::StringRef Check);

} // namespace tsukid
} // namespace tsuki

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKID_TIDYPROVIDER_H
