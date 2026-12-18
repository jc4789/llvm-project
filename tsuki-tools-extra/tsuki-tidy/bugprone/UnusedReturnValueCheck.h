//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_UNUSEDRETURNVALUECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_UNUSEDRETURNVALUECHECK_H

#include "../TsukiTidyCheck.h"
#include <string>

namespace tsuki::tidy::bugprone {

/// Detects function calls where the return value is unused.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/bugprone/unused-return-value.html
class UnusedReturnValueCheck : public TsukiTidyCheck {
public:
  UnusedReturnValueCheck(StringRef Name, TsukiTidyContext *Context);
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  std::optional<TraversalKind> getCheckTraversalKind() const override {
    return TK_IgnoreUnlessSpelledInSource;
  }

private:
  const std::vector<StringRef> CheckedFunctions;
  const std::vector<StringRef> CheckedReturnTypes;

protected:
  UnusedReturnValueCheck(StringRef Name, TsukiTidyContext *Context,
                         std::vector<StringRef> CheckedFunctions);
  UnusedReturnValueCheck(StringRef Name, TsukiTidyContext *Context,
                         std::vector<StringRef> CheckedFunctions,
                         std::vector<StringRef> CheckedReturnTypes,
                         bool AllowCastToVoid);
  bool AllowCastToVoid;
};

} // namespace tsuki::tidy::bugprone

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_UNUSEDRETURNVALUECHECK_H
