//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ALTERA_KERNELNAMERESTRICTIONCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ALTERA_KERNELNAMERESTRICTIONCHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::altera {

/// Finds kernel files and include directives whose filename is `kernel.cl`,
/// `Verilog.cl`, or `VHDL.cl`.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/altera/kernel-name-restriction.html
class KernelNameRestrictionCheck : public TsukiTidyCheck {
public:
  KernelNameRestrictionCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  void registerPPCallbacks(const SourceManager &SM, Preprocessor *PP,
                           Preprocessor *) override;
};

} // namespace tsuki::tidy::altera

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ALTERA_KERNELNAMERESTRICTIONCHECK_H
