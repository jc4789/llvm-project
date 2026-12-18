//===--- LowerModule.h - Abstracts CIR's module lowering --------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file partially mimics tsuki/lib/CodeGen/CodeGenModule.h. The queries are
// adapted to operate on the CIR dialect, however.
//
//===----------------------------------------------------------------------===//

#ifndef TSUKI_LIB_CIR_DIALECT_TRANSFORMS_TARGETLOWERING_LOWERMODULE_H
#define TSUKI_LIB_CIR_DIALECT_TRANSFORMS_TARGETLOWERING_LOWERMODULE_H

#include "CIRCXXABI.h"
#include "TargetLoweringInfo.h"
#include "mlir/IR/BuiltinOps.h"
#include "tsuki/Basic/CodeGenOptions.h"
#include "tsuki/Basic/LangOptions.h"
#include "tsuki/Basic/TargetInfo.h"
#include "tsuki/CIR/Dialect/IR/CIRDialect.h"
#include "tsuki/CIR/MissingFeatures.h"
#include <memory>

namespace cir {

class LowerModule {
  mlir::ModuleOp module;
  const std::unique_ptr<tsuki::TargetInfo> target;
  std::unique_ptr<TargetLoweringInfo> targetLoweringInfo;
  std::unique_ptr<CIRCXXABI> abi;

public:
  LowerModule(tsuki::LangOptions langOpts, tsuki::CodeGenOptions codeGenOpts,
              mlir::ModuleOp &module,
              std::unique_ptr<tsuki::TargetInfo> target);
  ~LowerModule() = default;

  tsuki::TargetCXXABI::Kind getCXXABIKind() const {
    assert(!cir::MissingFeatures::lowerModuleLangOpts());
    return target->getCXXABI().getKind();
  }

  CIRCXXABI &getCXXABI() const { return *abi; }
  const tsuki::TargetInfo &getTarget() const { return *target; }
  mlir::MLIRContext *getMLIRContext() { return module.getContext(); }

  const TargetLoweringInfo &getTargetLoweringInfo();
};

std::unique_ptr<LowerModule> createLowerModule(mlir::ModuleOp module);

} // namespace cir

#endif // TSUKI_LIB_CIR_DIALECT_TRANSFORMS_TARGETLOWERING_LOWERMODULE_H
