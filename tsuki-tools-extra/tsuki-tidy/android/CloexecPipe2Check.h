//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ANDROID_CLOEXECPIPE2CHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ANDROID_CLOEXECPIPE2CHECK_H

#include "CloexecCheck.h"

namespace tsuki::tidy::android {

/// Finds code that uses pipe2() without using the O_CLOEXEC flag.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/android/cloexec-pipe2.html
class CloexecPipe2Check : public CloexecCheck {
public:
  CloexecPipe2Check(StringRef Name, TsukiTidyContext *Context)
      : CloexecCheck(Name, Context) {}
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::android

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ANDROID_CLOEXECPIPE2CHECK_H
