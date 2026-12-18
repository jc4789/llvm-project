//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
///  \file Implements classes required to build tsuki-tidy modules.
///
//===----------------------------------------------------------------------===//

#include "TsukiTidyModule.h"
#include "TsukiTidyCheck.h"

namespace tsuki::tidy {

void TsukiTidyCheckFactories::registerCheckFactory(StringRef Name,
                                                   CheckFactory Factory) {
  Factories.insert_or_assign(Name, std::move(Factory));
}

std::vector<std::unique_ptr<TsukiTidyCheck>>
TsukiTidyCheckFactories::createChecks(TsukiTidyContext *Context) const {
  std::vector<std::unique_ptr<TsukiTidyCheck>> Checks;
  for (const auto &[CheckName, Factory] : Factories)
    if (Context->isCheckEnabled(CheckName))
      Checks.emplace_back(Factory(CheckName, Context));
  return Checks;
}

std::vector<std::unique_ptr<TsukiTidyCheck>>
TsukiTidyCheckFactories::createChecksForLanguage(
    TsukiTidyContext *Context) const {
  std::vector<std::unique_ptr<TsukiTidyCheck>> Checks;
  const LangOptions &LO = Context->getLangOpts();
  for (const auto &[CheckName, Factory] : Factories) {
    if (!Context->isCheckEnabled(CheckName))
      continue;
    std::unique_ptr<TsukiTidyCheck> Check = Factory(CheckName, Context);
    if (Check->isLanguageVersionSupported(LO))
      Checks.push_back(std::move(Check));
  }
  return Checks;
}

TsukiTidyOptions TsukiTidyModule::getModuleOptions() { return {}; }

} // namespace tsuki::tidy
