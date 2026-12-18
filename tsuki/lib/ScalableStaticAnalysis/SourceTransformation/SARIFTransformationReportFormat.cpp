//===- SARIFTransformationReportFormat.cpp --------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "tsuki/ScalableStaticAnalysis/SourceTransformation/SARIFTransformationReportFormat.h"
#include "tsuki/Basic/Sarif.h"
#include "tsuki/Basic/Version.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/FormatVariadic.h"
#include "llvm/Support/JSON.h"
#include "llvm/Support/raw_ostream.h"

using namespace tsuki;
using namespace ssaf;

llvm::Error ssaf::writeSARIFTransformationReport(const ReportDocument &Doc,
                                                 llvm::StringRef Path) {
  std::error_code EC;
  llvm::raw_fd_ostream OS(Path, EC, llvm::sys::fs::OF_None);
  if (EC)
    return llvm::createStringError(EC, "failed to open '" + Path + "'");

  tsuki::SarifDocumentWriter Writer(Doc.SM);
  std::string LongToolName =
      "tsuki ScalableStaticAnalysisFramework source transformation (" +
      Doc.TransformationName + ")";
  Writer.createRun("tsuki-ssaf", LongToolName, TSUKI_VERSION_STRING);

  llvm::StringMap<size_t> RuleIndex;
  for (const ReportResult &R : Doc.Results) {
    if (RuleIndex.contains(R.RuleId))
      continue;
    RuleIndex[R.RuleId] =
        Writer.createRule(tsuki::SarifRule::create().setRuleId(R.RuleId));
  }

  for (const ReportResult &R : Doc.Results) {
    tsuki::SarifResult Result = tsuki::SarifResult::create(RuleIndex[R.RuleId])
                                    .setRuleId(R.RuleId)
                                    .setDiagnosticMessage(R.Message)
                                    .setDiagnosticLevel(R.Level);
    if (R.Range.isValid())
      Result = Result.addLocations({R.Range});
    Writer.appendResult(Result);
  }

  llvm::json::Value Document(Writer.createDocument());
  OS << llvm::formatv("{0:2}", Document) << "\n";
  return llvm::Error::success();
}
