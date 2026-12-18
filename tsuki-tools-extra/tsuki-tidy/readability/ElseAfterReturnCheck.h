//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_ELSEAFTERRETURNCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_ELSEAFTERRETURNCHECK_H

#include "../TsukiTidyCheck.h"
#include "llvm/ADT/DenseMap.h"

namespace tsuki::tidy::readability {

/// Flags the usages of `else` after `return`.
///
/// https://llvm.org/docs/CodingStandards.html#don-t-use-else-after-a-return
class ElseAfterReturnCheck : public TsukiTidyCheck {
public:
  ElseAfterReturnCheck(StringRef Name, TsukiTidyContext *Context);

  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  void registerPPCallbacks(const SourceManager &SM, Preprocessor *PP,
                           Preprocessor *ModuleExpanderPP) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  std::optional<TraversalKind> getCheckTraversalKind() const override {
    return TK_IgnoreUnlessSpelledInSource;
  }

  using ConditionalBranchMap =
      llvm::DenseMap<FileID, SmallVector<SourceRange, 1>>;

private:
  const bool WarnOnUnfixable;
  const bool WarnOnConditionVariables;
  ConditionalBranchMap PPConditionals;
};

} // namespace tsuki::tidy::readability

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_ELSEAFTERRETURNCHECK_H
