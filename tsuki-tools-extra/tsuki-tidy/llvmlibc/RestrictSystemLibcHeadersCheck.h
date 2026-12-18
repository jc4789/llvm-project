//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_LLVMLIBC_RESTRICTSYSTEMLIBCHEADERSCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_LLVMLIBC_RESTRICTSYSTEMLIBCHEADERSCHECK_H

#include "../TsukiTidyCheck.h"
#include "../portability/RestrictSystemIncludesCheck.h"

namespace tsuki::tidy::llvm_libc {

/// Warns of accidental inclusions of system libc headers that aren't
/// compiler provided.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/llvmlibc/restrict-system-libc-headers.html
class RestrictSystemLibcHeadersCheck
    : public portability::RestrictSystemIncludesCheck {
public:
  RestrictSystemLibcHeadersCheck(StringRef Name, TsukiTidyContext *Context)
      : portability::RestrictSystemIncludesCheck(Name, Context, "-*") {}
  void registerPPCallbacks(const SourceManager &SM, Preprocessor *PP,
                           Preprocessor *ModuleExpanderPP) override;
};

} // namespace tsuki::tidy::llvm_libc

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_LLVMLIBC_RESTRICTSYSTEMLIBCHEADERSCHECK_H
