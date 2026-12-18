//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_UTILS_NAMESPACEALIASER_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_UTILS_NAMESPACEALIASER_H

#include "tsuki/AST/ASTContext.h"
#include "tsuki/AST/Stmt.h"
#include "tsuki/Basic/Diagnostic.h"
#include "tsuki/Basic/SourceManager.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/StringMap.h"
#include <map>
#include <optional>

namespace tsuki::tidy::utils {

// This class creates function-level namespace aliases.
class NamespaceAliaser {
public:
  explicit NamespaceAliaser(const SourceManager &SourceMgr);
  // Adds a namespace alias for \p Namespace valid near \p
  // Statement. Picks the first available name from \p Abbreviations.
  // Returns ``std::nullopt`` if an alias already exists or there is an error.
  std::optional<FixItHint>
  createAlias(ASTContext &Context, const Stmt &Statement, StringRef Namespace,
              const std::vector<std::string> &Abbreviations);

  // Get an alias name for \p Namespace valid at \p Statement. Returns \p
  // Namespace if there is no alias.
  std::string getNamespaceName(ASTContext &Context, const Stmt &Statement,
                               StringRef Namespace) const;

private:
  const SourceManager &SourceMgr;
  llvm::DenseMap<const FunctionDecl *, llvm::StringMap<std::string>>
      AddedAliases;
};

} // namespace tsuki::tidy::utils

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_UTILS_NAMESPACEALIASER_H
