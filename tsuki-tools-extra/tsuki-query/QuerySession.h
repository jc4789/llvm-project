//===--- QuerySession.h - tsuki-query ---------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_QUERY_QUERY_SESSION_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_QUERY_QUERY_SESSION_H

#include "tsuki/AST/ASTTypeTraits.h"
#include "tsuki/ASTMatchers/Dynamic/VariantValue.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringMap.h"

namespace tsuki {

class ASTUnit;

namespace query {

/// Represents the state for a particular tsuki-query session.
class QuerySession {
public:
  QuerySession(llvm::ArrayRef<std::unique_ptr<ASTUnit>> ASTs)
      : ASTs(ASTs), PrintOutput(false), DiagOutput(true),
        DetailedASTOutput(false), BindRoot(true), PrintMatcher(false),
        EnableProfile(false), Terminate(false), TK(TK_AsIs) {}

  llvm::ArrayRef<std::unique_ptr<ASTUnit>> ASTs;

  bool PrintOutput;
  bool DiagOutput;
  bool DetailedASTOutput;

  bool BindRoot;
  bool PrintMatcher;
  bool EnableProfile;
  bool Terminate;

  TraversalKind TK;
  llvm::StringMap<ast_matchers::dynamic::VariantValue> NamedValues;
};

} // namespace query
} // namespace tsuki

#endif
