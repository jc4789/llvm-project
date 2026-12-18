//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ABSEIL_STRINGFINDSTRCONTAINSCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ABSEIL_STRINGFINDSTRCONTAINSCHECK_H

#include "../TsukiTidyCheck.h"
#include "../utils/TransformerTsukiTidyCheck.h"

namespace tsuki::tidy::abseil {

/// Finds s.find(...) == string::npos comparisons (for various string-like
/// types) and suggests replacing with absl::StrContains.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/abseil/string-find-str-contains.html
class StringFindStrContainsCheck : public utils::TransformerTsukiTidyCheck {
public:
  StringFindStrContainsCheck(StringRef Name, TsukiTidyContext *Context);
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override;
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;

private:
  const std::vector<StringRef> StringLikeClassesOption;
  const StringRef AbseilStringsMatchHeaderOption;
};

} // namespace tsuki::tidy::abseil

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ABSEIL_STRINGFINDSTRCONTAINSCHECK_H
