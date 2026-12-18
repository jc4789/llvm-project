//===- unittests/Driver/SimpleDiagnosticConsumer.h ------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Simple diagnostic consumer to grab up diagnostics for testing.
//
//===----------------------------------------------------------------------===//

#ifndef TSUKI_UNITTESTS_SIMPLEDIAGNOSTICCONSUMER_H
#define TSUKI_UNITTESTS_SIMPLEDIAGNOSTICCONSUMER_H

#include "tsuki/Driver/Driver.h"
#include "tsuki/Basic/Diagnostic.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/Support/VirtualFileSystem.h"

struct SimpleDiagnosticConsumer : public tsuki::DiagnosticConsumer {
  void HandleDiagnostic(tsuki::DiagnosticsEngine::Level DiagLevel,
                        const tsuki::Diagnostic &Info) override {
    if (DiagLevel == tsuki::DiagnosticsEngine::Level::Error) {
      Errors.emplace_back();
      Info.FormatDiagnostic(Errors.back());
    } else {
      Msgs.emplace_back();
      Info.FormatDiagnostic(Msgs.back());
    }
  }
  void clear() override {
    Msgs.clear();
    Errors.clear();
    DiagnosticConsumer::clear();
  }
  std::vector<llvm::SmallString<32>> Msgs;
  std::vector<llvm::SmallString<32>> Errors;
};

// Using SimpleDiagnosticConsumer, this function makes a tsuki Driver, suitable
// for testing situations where it will only ever be used for emitting
// diagnostics, such as being passed to `MultilibSet::select`.
inline tsuki::driver::Driver diagnostic_test_driver() {
  auto InMemoryFileSystem =
      llvm::makeIntrusiveRefCnt<llvm::vfs::InMemoryFileSystem>();
  auto *DiagConsumer = new SimpleDiagnosticConsumer;
  tsuki::DiagnosticOptions DiagOpts;
  tsuki::DiagnosticsEngine Diags(tsuki::DiagnosticIDs::create(), DiagOpts,
                                 DiagConsumer);
  return tsuki::driver::Driver("/bin/tsuki", "", Diags, "", InMemoryFileSystem);
}

#endif // TSUKI_UNITTESTS_SIMPLEDIAGNOSTICCONSUMER_H
