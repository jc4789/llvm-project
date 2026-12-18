//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_COROUTINEHOSTILERAIICHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_COROUTINEHOSTILERAIICHECK_H

#include "../TsukiTidyCheck.h"
#include "tsuki/AST/ASTTypeTraits.h"
#include "tsuki/ASTMatchers/ASTMatchFinder.h"
#include "llvm/ADT/StringRef.h"
#include <vector>

namespace tsuki::tidy::misc {

/// Detects when objects of certain hostile RAII types persists across
/// suspension points in a coroutine. Such hostile types include scoped-lockable
/// types and types belonging to a configurable denylist.
///
///  For the user-facing documentation see:
///  https://tsuki.llvm.org/extra/tsuki-tidy/checks/misc/coroutine-hostile-raii.html
class CoroutineHostileRAIICheck : public TsukiTidyCheck {
public:
  CoroutineHostileRAIICheck(StringRef Name, TsukiTidyContext *Context);

  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus20;
  }

  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;

  std::optional<TraversalKind> getCheckTraversalKind() const override {
    return TK_AsIs;
  }

private:
  // List of fully qualified types which should not persist across a suspension
  // point in a coroutine.
  std::vector<StringRef> RAIITypesList;
  // List of fully qualified awaitable types which are considered safe to
  // co_await.
  std::vector<StringRef> AllowedAwaitablesList;
  // List of callees whose return values are considered safe to directly
  // co_await.
  std::vector<StringRef> AllowedCallees;
};

} // namespace tsuki::tidy::misc

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_COROUTINEHOSTILERAIICHECK_H
