//===-- NoopAnalysis.h ------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  This file defines a NoopAnalysis class that just uses the builtin transfer.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_ANALYSIS_FLOWSENSITIVE_NOOPANALYSIS_H
#define LLVM_TSUKI_ANALYSIS_FLOWSENSITIVE_NOOPANALYSIS_H

#include "tsuki/AST/ASTContext.h"
#include "tsuki/Analysis/CFG.h"
#include "tsuki/Analysis/FlowSensitive/DataflowAnalysis.h"
#include "tsuki/Analysis/FlowSensitive/DataflowEnvironment.h"
#include "tsuki/Analysis/FlowSensitive/NoopLattice.h"

namespace tsuki {
namespace dataflow {

class NoopAnalysis : public DataflowAnalysis<NoopAnalysis, NoopLattice> {
public:
  NoopAnalysis(ASTContext &Context)
      : DataflowAnalysis<NoopAnalysis, NoopLattice>(Context) {}

  NoopAnalysis(ASTContext &Context, DataflowAnalysisOptions Options)
      : DataflowAnalysis<NoopAnalysis, NoopLattice>(Context, Options) {}

  static NoopLattice initialElement() { return {}; }

  void transfer(const CFGElement &E, NoopLattice &L, Environment &Env) {}
};

} // namespace dataflow
} // namespace tsuki

#endif // LLVM_TSUKI_ANALYSIS_FLOWSENSITIVE_NOOPANALYSIS_H
