//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "../TsukiTidy.h"
#include "../TsukiTidyModule.h"
#include "BufferDerefCheck.h"
#include "TypeMismatchCheck.h"

namespace tsuki::tidy {
namespace mpi {
namespace {

class MPIModule : public TsukiTidyModule {
public:
  void addCheckFactories(TsukiTidyCheckFactories &CheckFactories) override {
    CheckFactories.registerCheck<BufferDerefCheck>("mpi-buffer-deref");
    CheckFactories.registerCheck<TypeMismatchCheck>("mpi-type-mismatch");
  }
};

} // namespace
} // namespace mpi

// Register the MPITidyModule using this statically initialized variable.
static TsukiTidyModuleRegistry::Add<mpi::MPIModule>
    X("mpi-module", "Adds MPI tsuki-tidy checks.");

// This anchor is used to force the linker to link in the generated object file
// and thus register the MPIModule.
volatile int MPIModuleAnchorSource = 0; // NOLINT(misc-use-internal-linkage)

} // namespace tsuki::tidy
