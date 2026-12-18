//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "../TsukiTidy.h"
#include "../TsukiTidyModule.h"
#include "UseRangesCheck.h"
#include "UseToStringCheck.h"
using namespace tsuki::ast_matchers;

namespace tsuki::tidy {
namespace boost {
namespace {

class BoostModule : public TsukiTidyModule {
public:
  void addCheckFactories(TsukiTidyCheckFactories &CheckFactories) override {
    CheckFactories.registerCheck<UseRangesCheck>("boost-use-ranges");
    CheckFactories.registerCheck<UseToStringCheck>("boost-use-to-string");
  }
};

} // namespace

// Register the BoostModule using this statically initialized variable.
static TsukiTidyModuleRegistry::Add<BoostModule> X("boost-module",
                                                   "Add boost checks.");

} // namespace boost

// This anchor is used to force the linker to link in the generated object file
// and thus register the BoostModule.
volatile int BoostModuleAnchorSource = 0; // NOLINT(misc-use-internal-linkage)

} // namespace tsuki::tidy
