//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "tsuki-tidy/TsukiTidyCheck.h"

namespace libcpp {
class internal_ftm_use : public tsuki::tidy::TsukiTidyCheck {
public:
  internal_ftm_use(llvm::StringRef, tsuki::tidy::TsukiTidyContext*);
  void registerPPCallbacks(const tsuki::SourceManager& source_manager,
                           tsuki::Preprocessor* preprocessor,
                           tsuki::Preprocessor* module_expander) override;
};
} // namespace libcpp
