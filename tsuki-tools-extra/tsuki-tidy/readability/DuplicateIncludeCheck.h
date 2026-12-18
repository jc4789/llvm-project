//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_DUPLICATEINCLUDECHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_DUPLICATEINCLUDECHECK_H

#include "../TsukiTidyCheck.h"

namespace tsuki::tidy::readability {

/// \brief Find and remove duplicate #include directives.
///
/// Only consecutive include directives without any other preprocessor
/// directives between them are analyzed.
class DuplicateIncludeCheck : public TsukiTidyCheck {
public:
  DuplicateIncludeCheck(StringRef Name, TsukiTidyContext *Context);

  void registerPPCallbacks(const SourceManager &SM, Preprocessor *PP,
                           Preprocessor *ModuleExpanderPP) override;
  void storeOptions(TsukiTidyOptions::OptionMap &Opts) override;

private:
  // Semicolon-separated list of regexes or file names to ignore from duplicate
  // warnings.
  const std::vector<StringRef> IgnoredFilesList;
};

} // namespace tsuki::tidy::readability

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_READABILITY_DUPLICATEINCLUDECHECK_H
