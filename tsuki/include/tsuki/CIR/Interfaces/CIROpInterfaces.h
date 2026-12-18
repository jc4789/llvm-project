//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Defines the interface to CIR operations.
//
//===----------------------------------------------------------------------===//

#ifndef TSUKI_CIR_INTERFACES_CIR_OP_H
#define TSUKI_CIR_INTERFACES_CIR_OP_H

#include "mlir/IR/Attributes.h"
#include "mlir/IR/Operation.h"
#include "mlir/IR/Value.h"
#include "mlir/Interfaces/CallInterfaces.h"

#include "tsuki/AST/Attr.h"
#include "tsuki/AST/DeclTemplate.h"
#include "tsuki/AST/Mangle.h"
#include "tsuki/CIR/Dialect/IR/CIROpsEnums.h"

/// Include the generated interface declarations.
#include "tsuki/CIR/Interfaces/CIROpInterfaces.h.inc"

#endif // TSUKI_CIR_INTERFACES_CIR_OP_H
