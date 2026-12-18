//===--- QueryCheck.h - tsuki-tidy ------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_CUSTOM_QUERYCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_CUSTOM_QUERYCHECK_H

#include "../TsukiTidyCheck.h"
#include "tsuki/ASTMatchers/Dynamic/VariantValue.h"
#include "tsuki/Basic/DiagnosticIDs.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringMap.h"

namespace tsuki::tidy::custom {

/// Implement of Tsuki-Query based check.
/// Not directly visible to users.
class QueryCheck : public TsukiTidyCheck {
public:
  QueryCheck(StringRef Name, const TsukiTidyOptions::CustomCheckValue &V,
             TsukiTidyContext *Context);
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;

private:
  SmallVector<ast_matchers::dynamic::DynTypedMatcher> Matchers;
  using BindNameMapToDiagMessage = llvm::StringMap<SmallVector<std::string>>;
  using DiagMaps =
      llvm::DenseMap<DiagnosticIDs::Level, BindNameMapToDiagMessage>;
  DiagMaps Diags;
};

} // namespace tsuki::tidy::custom

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_CUSTOM_QUERYCHECK_H
