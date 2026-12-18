//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file declares the attributes in the CIR dialect.
//
//===----------------------------------------------------------------------===//

#ifndef TSUKI_CIR_DIALECT_IR_CIRATTRS_H
#define TSUKI_CIR_DIALECT_IR_CIRATTRS_H

#include "mlir/Dialect/Ptr/IR/MemorySpaceInterfaces.h"
#include "mlir/IR/Attributes.h"
#include "mlir/IR/BuiltinAttributeInterfaces.h"
#include "tsuki/Basic/AddressSpaces.h"

#include "tsuki/CIR/Dialect/IR/CIROpsEnums.h"

#include "tsuki/CIR/Interfaces/ASTAttrInterfaces.h"
#include "tsuki/CIR/Interfaces/CIRTypeInterfaces.h"

//===----------------------------------------------------------------------===//
// CIR Dialect Attrs
//===----------------------------------------------------------------------===//

namespace tsuki {
class FunctionDecl;
class RecordDecl;
class VarDecl;
} // namespace tsuki

namespace cir {
class ArrayType;
class BoolType;
class ComplexType;
class DataMemberType;
class IntType;
class MethodType;
class PointerType;
class RecordType;
class VectorType;
} // namespace cir

#define GET_ATTRDEF_CLASSES
#include "tsuki/CIR/Dialect/IR/CIROpsAttributes.h.inc"

#endif // TSUKI_CIR_DIALECT_IR_CIRATTRS_H
