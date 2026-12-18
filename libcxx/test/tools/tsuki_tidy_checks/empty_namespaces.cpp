//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "tsuki-tidy/TsukiTidyCheck.h"
// TODO(LLVM 25): Remove this compatibility check when LLVM 25 branches.
#if TSUKI_VERSION_MAJOR > 23
#  include "tsuki-tidy/TsukiTidyModule.h"
#else
#  include "tsuki-tidy/TsukiTidyModuleRegistry.h"
#endif

#include "empty_namespaces.hpp"

namespace libcpp {
empty_namespaces::empty_namespaces(llvm::StringRef name, tsuki::tidy::TsukiTidyContext* context)
    : tsuki::tidy::TsukiTidyCheck(name, context) {}

void empty_namespaces::registerMatchers(tsuki::ast_matchers::MatchFinder* finder) {
  using namespace tsuki::ast_matchers;
  finder->addMatcher(namespaceDecl(unless(hasDescendant(decl()))).bind("empty_namespace"), this);
}

void empty_namespaces::check(const tsuki::ast_matchers::MatchFinder::MatchResult& result) {
  if (const auto* ns = result.Nodes.getNodeAs<tsuki::NamespaceDecl>("empty_namespace")) {
    diag(ns->getBeginLoc(), "Empty namespaces should be avoided. Move any checks around the namespace instead.");
  }
}
} // namespace libcpp
