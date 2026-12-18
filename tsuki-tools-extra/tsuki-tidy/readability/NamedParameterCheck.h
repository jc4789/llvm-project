//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_NAMEDPARAMETERCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_NAMEDPARAMETERCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::readability {

/// Find functions with unnamed arguments.
///
/// The check implements the following rule originating in the Google C++ Style
/// Guide:
///
/// https://google.github.io/styleguide/cppguide.html#Function_Declarations_and_Definitions
///
/// All parameters should be named, with identical names in the declaration and
/// implementation.
///
/// Corresponding cpplint.py check name: 'readability/function'.
class NamedParameterCheck : public TsukiTidyCheck {
public:
  NamedParameterCheck(StringRef Name, TsukiTidyContext *Context);
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  std::optional<TraversalKind> getCheckTraversalKind() const override {
    return TK_IgnoreUnlessSpelledInSource;
  }

private:
  const bool InsertPlainNamesInForwardDecls;
};

} // namespace tsuki::tidy::readability

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_NAMEDPARAMETERCHECK_H
