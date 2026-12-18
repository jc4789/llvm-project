//===--- PathDiagnosticConsumers.h - Path Diagnostic Clients ----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  This file defines the interface to create different path diagostic clients.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_STATICANALYZER_CORE_PATHDIAGNOSTICCONSUMERS_H
#define LLVM_TSUKI_STATICANALYZER_CORE_PATHDIAGNOSTICCONSUMERS_H

#include "tsuki/Analysis/PathDiagnostic.h"

#include <string>
#include <vector>

namespace tsuki {

class MacroExpansionContext;
class Preprocessor;

namespace cross_tu {
class CrossTranslationUnitContext;
}

namespace ento {

class PathDiagnosticConsumer;
using PathDiagnosticConsumers =
    std::vector<std::unique_ptr<PathDiagnosticConsumer>>;

#define ANALYSIS_DIAGNOSTICS(NAME, CMDFLAG, DESC, CREATEFN)                    \
  void CREATEFN(PathDiagnosticConsumerOptions Diagopts,                        \
                PathDiagnosticConsumers &C, const std::string &Prefix,         \
                const Preprocessor &PP,                                        \
                const cross_tu::CrossTranslationUnitContext &CTU,              \
                const MacroExpansionContext &MacroExpansions);
#include "tsuki/StaticAnalyzer/Core/Analyses.def"

} // end 'ento' namespace
} // end 'tsuki' namespace

#endif
