//===---- SPIRV.cpp - SPIR-V-specific CIR CodeGen -------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This provides SPIR-V-specific CIR CodeGen logic for function attributes.
//
//===----------------------------------------------------------------------===//

#include "../CIRGenModule.h"
#include "../TargetInfo.h"

#include "tsuki/AST/Attr.h"
#include "tsuki/AST/Decl.h"
#include "tsuki/CIR/Dialect/IR/CIRDialect.h"

using namespace tsuki;
using namespace tsuki::CIRGen;

namespace {

class SPIRVABIInfo : public ABIInfo {
public:
  SPIRVABIInfo(CIRGenTypes &cgt) : ABIInfo(cgt) {}
};

class SPIRVTargetCIRGenInfo : public TargetCIRGenInfo {
public:
  SPIRVTargetCIRGenInfo(CIRGenTypes &cgt)
      : TargetCIRGenInfo(std::make_unique<SPIRVABIInfo>(cgt)) {}

  void setTargetAttributes(const tsuki::Decl *decl, mlir::Operation *global,
                           CIRGenModule &cgm) const override {
    auto globalValue = mlir::cast<cir::CIRGlobalValueInterface>(global);
    if (globalValue.isDeclaration())
      return;

    const auto *fd = dyn_cast_or_null<FunctionDecl>(decl);
    if (!fd)
      return;

    if (cgm.getLangOpts().OpenCL &&
        DeviceKernelAttr::isOpenCLSpelling(fd->getAttr<DeviceKernelAttr>())) {
      auto func = mlir::cast<cir::FuncOp>(global);
      func.setCallingConv(cir::CallingConv::SpirKernel);
    }
  }
};

} // namespace

std::unique_ptr<TargetCIRGenInfo>
tsuki::CIRGen::createSPIRVTargetCIRGenInfo(CIRGenTypes &cgt) {
  return std::make_unique<SPIRVTargetCIRGenInfo>(cgt);
}
