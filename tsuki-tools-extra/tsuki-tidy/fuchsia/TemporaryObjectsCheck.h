//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_FUCHSIA_TEMPORARYOBJECTSCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_FUCHSIA_TEMPORARYOBJECTSCHECK_H

#include "../TsukiTidyCheck.h"
#include "../utils/OptionsUtils.h"

namespace tsuki::tidy::fuchsia {

/// Construction of specific temporary objects in the Zircon kernel is
/// discouraged.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/fuchsia/temporary-objects.html
class TemporaryObjectsCheck : public TsukiTidyCheck {
public:
  TemporaryObjectsCheck(StringRef Name, TsukiTidyContext *Context);
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;

private:
  std::vector<StringRef> Names;
};

} // namespace tsuki::tidy::fuchsia

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_FUCHSIA_TEMPORARYOBJECTSCHECK_H
