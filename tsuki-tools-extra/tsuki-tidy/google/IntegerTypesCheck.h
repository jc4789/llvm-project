//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_GOOGLE_INTEGERTYPESCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_GOOGLE_INTEGERTYPESCHECK_H

#include "../TsukiTidyCheck.h"

#include <memory>

namespace tsuki {

class IdentifierTable;

namespace tidy::google::runtime {

/// Finds uses of `short`, `long` and `long long` and suggest replacing them
/// with `u?intXX(_t)?`.
///
/// Corresponding cpplint.py check: 'runtime/int'.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/google/runtime-int.html
class IntegerTypesCheck : public TsukiTidyCheck {
public:
  IntegerTypesCheck(StringRef Name, TsukiTidyContext *Context);
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus && !LangOpts.ObjC;
  }
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  std::optional<TraversalKind> getCheckTraversalKind() const override {
    return TK_IgnoreUnlessSpelledInSource;
  }

private:
  const StringRef UnsignedTypePrefix;
  const StringRef SignedTypePrefix;
  const StringRef TypeSuffix;

  std::unique_ptr<IdentifierTable> IdentTable;
};

} // namespace tidy::google::runtime
} // namespace tsuki

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_GOOGLE_INTEGERTYPESCHECK_H
