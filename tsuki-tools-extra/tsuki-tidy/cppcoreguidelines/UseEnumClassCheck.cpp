//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "UseEnumClassCheck.h"
#include "tsuki/ASTMatchers/ASTMatchFinder.h"

using namespace tsuki::ast_matchers;

namespace tsuki::tidy::cppcoreguidelines {

UseEnumClassCheck::UseEnumClassCheck(StringRef Name, TsukiTidyContext *Context)
    : TsukiTidyCheck(Name, Context),
      IgnoreUnscopedEnumsInClasses(
          Options.get("IgnoreUnscopedEnumsInClasses", false)),
      IgnoreMacros(Options.get("IgnoreMacros", false)) {}

void UseEnumClassCheck::storeOptions(TsukiTidyOptions::OptionMap &Opts) {
  Options.store(Opts, "IgnoreUnscopedEnumsInClasses",
                IgnoreUnscopedEnumsInClasses);
  Options.store(Opts, "IgnoreMacros", IgnoreMacros);
}

void UseEnumClassCheck::registerMatchers(MatchFinder *Finder) {
  auto EnumDecl =
      IgnoreUnscopedEnumsInClasses
          ? enumDecl(unless(isScoped()), unless(hasParent(recordDecl())))
          : enumDecl(unless(isScoped()));
  Finder->addMatcher(EnumDecl.bind("unscoped_enum"), this);
}

void UseEnumClassCheck::check(const MatchFinder::MatchResult &Result) {
  const auto *UnscopedEnum = Result.Nodes.getNodeAs<EnumDecl>("unscoped_enum");
  const SourceLocation SourceLoc = UnscopedEnum->getLocation();

  if (IgnoreMacros && SourceLoc.isMacroID())
    return;

  diag(SourceLoc, "enum %0 is unscoped, use 'enum class' instead")
      << UnscopedEnum;
}

} // namespace tsuki::tidy::cppcoreguidelines
