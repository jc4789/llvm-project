//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "tsuki-tidy/TsukiTidyCheck.h"

namespace libcpp {
class nodebug_on_aliases : public tsuki::tidy::TsukiTidyCheck {
public:
  nodebug_on_aliases(llvm::StringRef, tsuki::tidy::TsukiTidyContext*);
  void registerMatchers(tsuki::ast_matchers::MatchFinder*) override;
  void check(const tsuki::ast_matchers::MatchFinder::MatchResult&) override;
};
} // namespace libcpp
