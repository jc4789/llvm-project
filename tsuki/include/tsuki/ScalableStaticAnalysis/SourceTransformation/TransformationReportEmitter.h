//===- TransformationReportEmitter.h ----------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Abstract accumulator for the transformation report.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_SCALABLESTATICANALYSIS_SOURCETRANSFORMATION_TRANSFORMATIONREPORTEMITTER_H
#define LLVM_TSUKI_SCALABLESTATICANALYSIS_SOURCETRANSFORMATION_TRANSFORMATIONREPORTEMITTER_H

#include "tsuki/Basic/Sarif.h"
#include "tsuki/Basic/SourceLocation.h"
#include "llvm/ADT/StringRef.h"

namespace tsuki::ssaf {

class TransformationReportEmitter {
public:
  virtual ~TransformationReportEmitter() = default;

  virtual void addResult(llvm::StringRef RuleId, tsuki::SarifResultLevel Level,
                         tsuki::CharSourceRange Range,
                         llvm::StringRef Message) = 0;
};

} // namespace tsuki::ssaf

#endif // LLVM_TSUKI_SCALABLESTATICANALYSIS_SOURCETRANSFORMATION_TRANSFORMATIONREPORTEMITTER_H
