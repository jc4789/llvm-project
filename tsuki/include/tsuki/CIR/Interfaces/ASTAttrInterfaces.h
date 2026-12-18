//===- ASTAttrInterfaces.h - CIR AST Interfaces -----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef TSUKI_CIR_INTERFACES_ASTATTRINTERFACES_H
#define TSUKI_CIR_INTERFACES_ASTATTRINTERFACES_H

#include "mlir/IR/Attributes.h"

#include "tsuki/AST/Attr.h"
#include "tsuki/AST/Decl.h"
#include "tsuki/AST/DeclTemplate.h"

/// Include the generated interface declarations.
#include "tsuki/CIR/Interfaces/ASTAttrInterfaces.h.inc"

#endif // TSUKI_CIR_INTERFACES_ASTATTRINTERFACES_H
