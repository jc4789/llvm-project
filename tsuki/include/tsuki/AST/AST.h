//===--- AST.h - "Umbrella" header for AST library --------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  This file defines the interface to the AST classes.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_AST_AST_H
#define LLVM_TSUKI_AST_AST_H

// This header exports all AST interfaces.
#include "tsuki/AST/ASTContext.h"
#include "tsuki/AST/Decl.h"
#include "tsuki/AST/DeclCXX.h"
#include "tsuki/AST/DeclObjC.h"
#include "tsuki/AST/DeclTemplate.h"
#include "tsuki/AST/Expr.h"
#include "tsuki/AST/ExprObjC.h"
#include "tsuki/AST/StmtVisitor.h"
#include "tsuki/AST/Type.h"

#endif
