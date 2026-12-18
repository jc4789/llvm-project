//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "../TsukiTidy.h"
#include "../TsukiTidyModule.h"
#include "MustCheckErrsCheck.h"

namespace tsuki::tidy {
namespace linuxkernel {
namespace {

/// This module is for checks specific to the Linux kernel.
class LinuxKernelModule : public TsukiTidyModule {
public:
  void addCheckFactories(TsukiTidyCheckFactories &CheckFactories) override {
    CheckFactories.registerCheck<MustCheckErrsCheck>(
        "linuxkernel-must-check-errs");
  }
};

} // namespace

// Register the LinuxKernelTidyModule using this statically initialized
// variable.
static TsukiTidyModuleRegistry::Add<LinuxKernelModule>
    X("linux-module", "Adds checks specific to the Linux kernel.");
} // namespace linuxkernel

// This anchor is used to force the linker to link in the generated object file
// and thus register the LinuxKernelModule.
// NOLINTNEXTLINE(misc-use-internal-linkage)
volatile int LinuxKernelModuleAnchorSource = 0;

} // namespace tsuki::tidy
