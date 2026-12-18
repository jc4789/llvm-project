//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// Precompiled header for tsukiAST.
///
//===----------------------------------------------------------------------===//

#include "tsuki/AST/ASTContext.h"
#include "tsuki/AST/Attr.h"
#include "tsuki/AST/CanonicalType.h"
#include "tsuki/AST/Decl.h"
#include "tsuki/AST/DeclCXX.h"
#include "tsuki/AST/DeclObjC.h"
#include "tsuki/AST/DeclOpenMP.h"
#include "tsuki/AST/DeclTemplate.h"
#include "tsuki/AST/DynamicRecursiveASTVisitor.h"
#include "tsuki/AST/Expr.h"
#include "tsuki/AST/ExprCXX.h"
#include "tsuki/AST/ExprObjC.h"
#include "tsuki/AST/GlobalDecl.h"
#include "tsuki/AST/OpenMPClause.h"
#include "tsuki/AST/RecursiveASTVisitor.h"
#include "tsuki/AST/Stmt.h"
#include "tsuki/AST/StmtOpenMP.h"
#include "tsuki/AST/StmtVisitor.h"
#include "tsuki/AST/Type.h"
#include "llvm/Support/pch.h"
