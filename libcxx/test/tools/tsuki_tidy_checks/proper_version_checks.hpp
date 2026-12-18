//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "tsuki-tidy/TsukiTidyCheck.h"

namespace libcpp {
class proper_version_checks : public tsuki::tidy::TsukiTidyCheck {
public:
  proper_version_checks(llvm::StringRef, tsuki::tidy::TsukiTidyContext*);
  void registerPPCallbacks(const tsuki::SourceManager& source_manager,
                           tsuki::Preprocessor* preprocessor,
                           tsuki::Preprocessor* module_expander) override;
};
} // namespace libcpp
