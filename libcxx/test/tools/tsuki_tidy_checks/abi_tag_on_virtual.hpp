//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "tsuki-tidy/TsukiTidyCheck.h"

namespace libcpp {
class abi_tag_on_virtual : public tsuki::tidy::TsukiTidyCheck {
public:
  abi_tag_on_virtual(llvm::StringRef, tsuki::tidy::TsukiTidyContext*);
  void registerMatchers(tsuki::ast_matchers::MatchFinder*) override;
  void check(const tsuki::ast_matchers::MatchFinder::MatchResult&) override;
};
} // namespace libcpp
