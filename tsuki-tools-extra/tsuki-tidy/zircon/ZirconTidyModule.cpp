//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "../TsukiTidy.h"
#include "../TsukiTidyModule.h"
#include "../fuchsia/TemporaryObjectsCheck.h"

namespace tsuki::tidy {
namespace zircon {
namespace {

/// This module is for Zircon-specific checks.
class ZirconModule : public TsukiTidyModule {
public:
  void addCheckFactories(TsukiTidyCheckFactories &CheckFactories) override {
    CheckFactories.registerCheck<fuchsia::TemporaryObjectsCheck>(
        "zircon-temporary-objects");
  }
};

} // namespace

// Register the ZirconTidyModule using this statically initialized variable.
static TsukiTidyModuleRegistry::Add<ZirconModule>
    X("zircon-module", "Adds Zircon kernel checks (deprecated in LLVM 24).");
} // namespace zircon

// This anchor is used to force the linker to link in the generated object file
// and thus register the ZirconModule.
volatile int ZirconModuleAnchorSource = 0; // NOLINT(misc-use-internal-linkage)

} // namespace tsuki::tidy
