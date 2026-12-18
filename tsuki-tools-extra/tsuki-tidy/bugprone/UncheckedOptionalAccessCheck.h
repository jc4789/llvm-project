//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_UNCHECKEDOPTIONALACCESSCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_UNCHECKEDOPTIONALACCESSCHECK_H

#include "../TsukiTidyCheck.h"
#include "tsuki/ASTMatchers/ASTMatchFinder.h"
#include "tsuki/Analysis/FlowSensitive/Models/UncheckedOptionalAccessModel.h"

namespace tsuki::tidy::bugprone {

/// Warns when the code is unwrapping a `std::optional<T>`, `absl::optional<T>`,
/// or `base::std::optional<T>` object without assuring that it contains a
/// value.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/bugprone/unchecked-optional-access.html
class UncheckedOptionalAccessCheck : public TsukiTidyCheck {
public:
  UncheckedOptionalAccessCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context),
        ModelOptions{Options.get("IgnoreSmartPointerDereference", false),
                     Options.get("IgnoreValueCalls", false)} {}
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override {
    Options.store(Opts, "IgnoreSmartPointerDereference",
                  ModelOptions.IgnoreSmartPointerDereference);
    Options.store(Opts, "IgnoreValueCalls", ModelOptions.IgnoreValueCalls);
  }

private:
  dataflow::UncheckedOptionalAccessModelOptions ModelOptions;
};

} // namespace tsuki::tidy::bugprone

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_BUGPRONE_UNCHECKEDOPTIONALACCESSCHECK_H
