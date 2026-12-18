//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===---------------------------------------------------------------------===//
//
// Defines the interface to generically handle CIR loop operations.
//
//===----------------------------------------------------------------------===//

#ifndef TSUKI_CIR_INTERFACES_CIRLOOPOPINTERFACE_H
#define TSUKI_CIR_INTERFACES_CIRLOOPOPINTERFACE_H

#include "llvm/ADT/APInt.h"
#include "mlir/IR/BuiltinTypes.h"
#include "mlir/IR/OpDefinition.h"
#include "mlir/IR/Operation.h"
#include "mlir/Interfaces/ControlFlowInterfaces.h"
#include "mlir/Interfaces/LoopLikeInterface.h"

using llvm::APInt;
namespace cir {
namespace detail {

/// Verify invariants of the LoopOpInterface.
mlir::LogicalResult verifyLoopOpInterface(::mlir::Operation *op);

} // namespace detail
} // namespace cir

/// Include the tablegen'd interface declarations.
#include "tsuki/CIR/Interfaces/CIRLoopOpInterface.h.inc"

#endif // TSUKI_CIR_INTERFACES_CIRLOOPOPINTERFACE_H
