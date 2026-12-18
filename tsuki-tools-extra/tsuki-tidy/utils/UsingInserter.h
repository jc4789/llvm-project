//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_UTILS_USINGINSERTER_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_UTILS_USINGINSERTER_H

#include "tsuki/AST/Decl.h"
#include "tsuki/AST/Stmt.h"
#include "tsuki/Basic/Diagnostic.h"
#include "tsuki/Basic/SourceManager.h"
#include <optional>
#include <set>

namespace tsuki::tidy::utils {

// UsingInserter adds using declarations for |QualifiedName| to the surrounding
// function.
// This allows using a shorter name without clobbering other scopes.
class UsingInserter {
public:
  UsingInserter(const SourceManager &SourceMgr);

  // Creates a \p using declaration fixit. Returns ``std::nullopt`` on error
  // or if the using declaration already exists.
  std::optional<FixItHint> createUsingDeclaration(ASTContext &Context,
                                                  const Stmt &Statement,
                                                  StringRef QualifiedName);

  // Returns the unqualified version of the name if there is an
  // appropriate using declaration and the qualified name otherwise.
  StringRef getShortName(ASTContext &Context, const Stmt &Statement,
                         StringRef QualifiedName);

private:
  using NameInFunction = std::pair<const FunctionDecl *, std::string>;
  const SourceManager &SourceMgr;
  std::set<NameInFunction> AddedUsing;
};

} // namespace tsuki::tidy::utils
#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_UTILS_USINGINSERTER_H
