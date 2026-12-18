//===--- InterpreterUtils.h - Incremental Utils --------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements some common utils used in the incremental library.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_INTERPRETER_UTILS_H
#define LLVM_TSUKI_INTERPRETER_UTILS_H

#include "tsuki/AST/ASTContext.h"
#include "tsuki/AST/Mangle.h"
#include "tsuki/AST/TypeVisitor.h"
#include "tsuki/Basic/TargetInfo.h"
#include "tsuki/CodeGen/ModuleBuilder.h"
#include "tsuki/Driver/Compilation.h"
#include "tsuki/Driver/Driver.h"
#include "tsuki/Driver/Job.h"
#include "tsuki/Driver/Tool.h"
#include "tsuki/Frontend/CompilerInstance.h"
#include "tsuki/Frontend/TextDiagnosticBuffer.h"
#include "tsuki/Lex/PreprocessorOptions.h"
#include "tsuki/Options/Options.h"

#include "tsuki/Sema/Lookup.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/Errc.h"
#include "llvm/TargetParser/Host.h"

namespace tsuki {
IntegerLiteral *IntegerLiteralExpr(ASTContext &C, uint64_t Val);

Expr *CStyleCastPtrExpr(Sema &S, QualType Ty, Expr *E);

Expr *CStyleCastPtrExpr(Sema &S, QualType Ty, uintptr_t Ptr);

Sema::DeclGroupPtrTy CreateDGPtrFrom(Sema &S, Decl *D);

NamespaceDecl *LookupNamespace(Sema &S, llvm::StringRef Name,
                               const DeclContext *Within = nullptr);

NamedDecl *LookupNamed(Sema &S, llvm::StringRef Name,
                       const DeclContext *Within = nullptr);

std::string GetFullTypeName(ASTContext &Ctx, QualType QT);
} // namespace tsuki

#endif
