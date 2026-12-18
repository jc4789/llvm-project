//===- Transformation.h -----------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Abstract base class for source transformations. A Transformation is an
// ASTConsumer that consumes a previously computed WPASuite.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_SCALABLESTATICANALYSIS_SOURCETRANSFORMATION_TRANSFORMATION_H
#define LLVM_TSUKI_SCALABLESTATICANALYSIS_SOURCETRANSFORMATION_TRANSFORMATION_H

#include "tsuki/AST/ASTConsumer.h"
#include "tsuki/ScalableStaticAnalysis/Core/WholeProgramAnalysis/WPASuite.h"
#include "tsuki/ScalableStaticAnalysis/SourceTransformation/SourceEditEmitter.h"
#include "tsuki/ScalableStaticAnalysis/SourceTransformation/TransformationReportEmitter.h"

namespace tsuki::ssaf {

class Transformation : public tsuki::ASTConsumer {
public:
  Transformation(const WPASuite &Suite, SourceEditEmitter &Edits,
                 TransformationReportEmitter &Report)
      : Suite(Suite), Edits(Edits), Report(Report) {}

protected:
  const WPASuite &Suite;
  SourceEditEmitter &Edits;
  TransformationReportEmitter &Report;
};

} // namespace tsuki::ssaf

#endif // LLVM_TSUKI_SCALABLESTATICANALYSIS_SOURCETRANSFORMATION_TRANSFORMATION_H
