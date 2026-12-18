//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PORTABILITY_STDALLOCATORCONSTCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PORTABILITY_STDALLOCATORCONSTCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::portability {

/// Report use of ``std::vector<const T>`` (and similar containers of const
/// elements). These are not allowed in standard C++ due to undefined
/// ``std::allocator<const T>``. They do not compile with libstdc++ or MSVC.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/portability/std-allocator-const.html
class StdAllocatorConstCheck : public TsukiTidyCheck {
public:
  StdAllocatorConstCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }

  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::portability

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PORTABILITY_STDALLOCATORCONSTCHECK_H
