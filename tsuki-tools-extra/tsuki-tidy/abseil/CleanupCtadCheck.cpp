//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "CleanupCtadCheck.h"
#include "../utils/TransformerTsukiTidyCheck.h"
#include "tsuki/ASTMatchers/ASTMatchers.h"
#include "tsuki/Tooling/Transformer/RangeSelector.h"
#include "tsuki/Tooling/Transformer/RewriteRule.h"
#include "tsuki/Tooling/Transformer/Stencil.h"

using namespace ::tsuki::ast_matchers;
using namespace ::tsuki::transformer;

namespace tsuki::tidy::abseil {

static RewriteRuleWith<std::string> cleanupCtadCheckImpl() {
  auto WarningMessage = cat("prefer absl::Cleanup's class template argument "
                            "deduction pattern in C++17 and higher");

  return makeRule(
      declStmt(hasSingleDecl(varDecl(
          hasType(autoType()), hasTypeLoc(typeLoc().bind("auto_type_loc")),
          hasInitializer(hasDescendant(
              callExpr(callee(functionDecl(hasName("absl::MakeCleanup"))),
                       argumentCountIs(1))
                  .bind("make_cleanup_call")))))),
      {changeTo(node("auto_type_loc"), cat("absl::Cleanup")),
       changeTo(node("make_cleanup_call"), cat(callArgs("make_cleanup_call")))},
      WarningMessage);
}

CleanupCtadCheck::CleanupCtadCheck(StringRef Name, TsukiTidyContext *Context)
    : utils::TransformerTsukiTidyCheck(cleanupCtadCheckImpl(), Name, Context) {}

} // namespace tsuki::tidy::abseil
