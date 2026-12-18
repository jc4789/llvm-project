//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_HEADERINCLUDECYCLECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_HEADERINCLUDECYCLECHECK_H

#include "../TsukiTidyCheck.h"
#include <vector>

namespace tsuki::tidy::misc {

/// Check detects cyclic #include dependencies between user-defined headers.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/misc/header-include-cycle.html
class HeaderIncludeCycleCheck : public TsukiTidyCheck {
public:
  HeaderIncludeCycleCheck(StringRef Name, TsukiTidyContext *Context);
  void registerPPCallbacks(const SourceManager &SM, Preprocessor *PP,
                           Preprocessor *ModuleExpanderPP) override;
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;

private:
  const std::vector<StringRef> IgnoredFilesList;
};

} // namespace tsuki::tidy::misc

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MISC_HEADERINCLUDECYCLECHECK_H
