#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ABSEIL_UNCHECKEDSTATUSORACCESSCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ABSEIL_UNCHECKEDSTATUSORACCESSCHECK_H

#include "../TsukiTidyCheck.h"
#include "tsuki/ASTMatchers/ASTMatchFinder.h"

namespace tsuki::tidy::abseil {

// Warns when the code is unwrapping an absl::StatusOr<T> object without
// assuring that it contains a value.
//
// For details on the dataflow analysis implemented in this check see:
// tsuki/lib/Analysis/FlowSensitive/Models/UncheckedStatusOrAccessModel.cpp
class UncheckedStatusOrAccessCheck : public TsukiTidyCheck {
public:
  using TsukiTidyCheck::TsukiTidyCheck;
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override;
};

} // namespace tsuki::tidy::abseil

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_ABSEIL_UNCHECKEDSTATUSORACCESSCHECK_H
