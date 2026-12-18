//===- AnalysisResults.h - Shared analysis result types ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef EXAMPLE_PLUGIN_ANALYSIS_RESULTS_H
#define EXAMPLE_PLUGIN_ANALYSIS_RESULTS_H

#include "tsuki/ScalableStaticAnalysis/Core/Model/EntityId.h"
#include "tsuki/ScalableStaticAnalysis/Core/WholeProgramAnalysis/AnalysisName.h"
#include "tsuki/ScalableStaticAnalysis/Core/WholeProgramAnalysis/AnalysisResult.h"
#include <string>
#include <utility>
#include <vector>

namespace example_plugin {

struct TagsAnalysisResult final : tsuki::ssaf::AnalysisResult {
  static tsuki::ssaf::AnalysisName analysisName() {
    return tsuki::ssaf::AnalysisName("TagsAnalysisResult");
  }

  std::vector<std::string> Tags;
};

struct PairsAnalysisResult final : tsuki::ssaf::AnalysisResult {
  static tsuki::ssaf::AnalysisName analysisName() {
    return tsuki::ssaf::AnalysisName("PairsAnalysisResult");
  }

  std::vector<std::pair<tsuki::ssaf::EntityId, int>> PairCounts;
};

} // namespace example_plugin

#endif // EXAMPLE_PLUGIN_ANALYSIS_RESULTS_H
