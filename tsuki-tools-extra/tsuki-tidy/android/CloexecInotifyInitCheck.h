//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ANDROID_CLOEXECINOTIFYINITCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ANDROID_CLOEXECINOTIFYINITCHECK_H

#include "CloexecCheck.h"

namespace tsuki::tidy::android {

/// inotify_init() is better to be replaced by inotify_init1().
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/android/cloexec-inotify-init.html
class CloexecInotifyInitCheck : public CloexecCheck {
public:
  CloexecInotifyInitCheck(StringRef Name, TsukiTidyContext *Context)
      : CloexecCheck(Name, Context) {}
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace tsuki::tidy::android

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ANDROID_CLOEXECINOTIFYINITCHECK_H
