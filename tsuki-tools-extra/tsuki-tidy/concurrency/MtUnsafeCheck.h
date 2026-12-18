//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_CONCURRENCY_MTUNSAFECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_CONCURRENCY_MTUNSAFECHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::concurrency {

/// Checks that non-thread-safe functions are not used.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/concurrency/mt-unsafe.html
class MtUnsafeCheck : public TsukiTidyCheck {
public:
  MtUnsafeCheck(StringRef Name, TsukiTidyContext *Context);
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;

  enum class FunctionSet {
    Posix,
    Glibc,
    Any,
  };

private:
  const FunctionSet FuncSet;
};

} // namespace tsuki::tidy::concurrency

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_CONCURRENCY_MTUNSAFECHECK_H
