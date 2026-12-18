//===- SARIFTransformationReportFormat.h ------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Built-in SARIF 2.1.0 transformation-report writer. Drives tsuki's existing
// `SarifDocumentWriter`; emits no `fix` keys (source edits live in the
// separate edit file).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_SCALABLESTATICANALYSISFRAMEWORK_SOURCETRANSFORMATION_SARIFTRANSFORMATIONREPORTFORMAT_H
#define LLVM_TSUKI_SCALABLESTATICANALYSISFRAMEWORK_SOURCETRANSFORMATION_SARIFTRANSFORMATIONREPORTFORMAT_H

#include "tsuki/Basic/Sarif.h"
#include "tsuki/Basic/SourceLocation.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Error.h"
#include <string>
#include <vector>

namespace tsuki {
class SourceManager;
} // namespace tsuki

namespace tsuki::ssaf {

struct ReportResult {
  std::string RuleId;
  tsuki::SarifResultLevel Level;
  tsuki::CharSourceRange Range;
  std::string Message;
};

struct ReportDocument {
  std::string TransformationName;
  const tsuki::SourceManager &SM;
  std::vector<ReportResult> Results;
};

/// Writes \p Doc to \p Path as a SARIF JSON document.
llvm::Error writeSARIFTransformationReport(const ReportDocument &Doc,
                                           llvm::StringRef Path);

} // namespace tsuki::ssaf

#endif // LLVM_TSUKI_SCALABLESTATICANALYSISFRAMEWORK_SOURCETRANSFORMATION_SARIFTRANSFORMATIONREPORTFORMAT_H
