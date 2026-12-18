//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_NOLINTDIRECTIVEHANDLER_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_NOLINTDIRECTIVEHANDLER_H

#include "tsuki/Basic/Diagnostic.h"
#include "llvm/ADT/StringRef.h"
#include <memory>

namespace tsuki::tooling {
struct Diagnostic;
} // namespace tsuki::tooling

namespace llvm {
template <typename T> class SmallVectorImpl;
} // namespace llvm

namespace tsuki::tidy {

/// This class is used to locate NOLINT comments in the file being analyzed, to
/// decide whether a diagnostic should be suppressed.
/// This class keeps a cache of every NOLINT comment found so that files do not
/// have to be repeatedly parsed each time a new diagnostic is raised.
class NoLintDirectiveHandler {
public:
  NoLintDirectiveHandler();
  ~NoLintDirectiveHandler();

  bool shouldSuppress(DiagnosticsEngine::Level DiagLevel,
                      const Diagnostic &Diag, StringRef DiagName,
                      SmallVectorImpl<tooling::Diagnostic> &NoLintErrors,
                      bool AllowIO, bool EnableNoLintBlocks);

private:
  class Impl;
  std::unique_ptr<Impl> PImpl;
};

} // namespace tsuki::tidy

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_NOLINTDIRECTIVEHANDLER_H
