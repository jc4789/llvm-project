//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_CONCURRENCY_THREADCANCELTYPEASYNCHRONOUSCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_CONCURRENCY_THREADCANCELTYPEASYNCHRONOUSCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::concurrency {

/// Finds ``pthread_setcanceltype`` function calls where a thread's
/// cancellation type is set to asynchronous.
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/concurrency/thread-canceltype-asynchronous.html
class ThreadCanceltypeAsynchronousCheck : public TsukiTidyCheck {
public:
  ThreadCanceltypeAsynchronousCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::concurrency

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_CONCURRENCY_THREADCANCELTYPEASYNCHRONOUSCHECK_H
