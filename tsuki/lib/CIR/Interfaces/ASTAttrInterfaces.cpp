//====- ASTAttrInterfaces.cpp - Interface to AST Attributes ---------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Defines the interface to AST variable declaration attributes.
//
//===----------------------------------------------------------------------===//

#include "tsuki/CIR/Interfaces/ASTAttrInterfaces.h"
#include "tsuki/AST/Decl.h"
#include "tsuki/AST/Mangle.h"
#include "tsuki/CIR/Dialect/IR/CIRAttrs.h"

using namespace cir;

/// Include the generated attribute interfaces.
#include "tsuki/CIR/Interfaces/ASTAttrInterfaces.cpp.inc"
