//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PORTABILITY_AVOIDPRAGMAONCECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PORTABILITY_AVOIDPRAGMAONCECHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::portability {

/// Finds uses of ``#pragma once`` and suggests replacing them with standard
/// include guards (``#ifndef``/``#define``/``#endif``) for improved
/// portability.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/portability/avoid-pragma-once.html
class AvoidPragmaOnceCheck : public TsukiTidyCheck {
public:
  AvoidPragmaOnceCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus || LangOpts.C99;
  }

  void registerPPCallbacks(const SourceManager &SM, Preprocessor *PP,
                           Preprocessor *ModuleExpanderPP) override;
};

} // namespace tsuki::tidy::portability

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_PORTABILITY_AVOIDPRAGMAONCECHECK_H
