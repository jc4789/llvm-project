//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ANDROID_CLOEXECPIPECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ANDROID_CLOEXECPIPECHECK_H

#include "CloexecCheck.h"

namespace tsuki::tidy::android {

/// Suggests to replace calls to pipe() with calls to pipe2().
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/android/cloexec-pipe.html
class CloexecPipeCheck : public CloexecCheck {
public:
  CloexecPipeCheck(StringRef Name, TsukiTidyContext *Context)
      : CloexecCheck(Name, Context) {}
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::android

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ANDROID_CLOEXECPIPECHECK_H
