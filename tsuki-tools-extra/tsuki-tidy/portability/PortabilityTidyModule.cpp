//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "../TsukiTidy.h"
#include "../TsukiTidyModule.h"
#include "AvoidPragmaOnceCheck.h"
#include "NoAssemblerCheck.h"
#include "RestrictSystemIncludesCheck.h"
#include "SIMDIntrinsicsCheck.h"
#include "StdAllocatorConstCheck.h"
#include "TemplateVirtualMemberFunctionCheck.h"

namespace tsuki::tidy {
namespace portability {
namespace {

class PortabilityModule : public TsukiTidyModule {
public:
  void addCheckFactories(TsukiTidyCheckFactories &CheckFactories) override {
    CheckFactories.registerCheck<AvoidPragmaOnceCheck>(
        "portability-avoid-pragma-once");
    CheckFactories.registerCheck<NoAssemblerCheck>("portability-no-assembler");
    CheckFactories.registerCheck<RestrictSystemIncludesCheck>(
        "portability-restrict-system-includes");
    CheckFactories.registerCheck<SIMDIntrinsicsCheck>(
        "portability-simd-intrinsics");
    CheckFactories.registerCheck<StdAllocatorConstCheck>(
        "portability-std-allocator-const");
    CheckFactories.registerCheck<TemplateVirtualMemberFunctionCheck>(
        "portability-template-virtual-member-function");
  }
};

} // namespace

// Register the PortabilityModule using this statically initialized variable.
static TsukiTidyModuleRegistry::Add<PortabilityModule>
    X("portability-module", "Adds portability-related checks.");

} // namespace portability

// This anchor is used to force the linker to link in the generated object file
// and thus register the PortabilityModule.
// NOLINTNEXTLINE(misc-use-internal-linkage)
volatile int PortabilityModuleAnchorSource = 0;

} // namespace tsuki::tidy
