//===- FormatProviders.h - llvm::formatv support for SSAF types -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file provides llvm::format_provider specialisations for SSAF model
// types, enabling them to be used directly with llvm::formatv and ErrorBuilder.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_SCALABLESTATICANALYSIS_CORE_SUPPORT_FORMATPROVIDERS_H
#define LLVM_TSUKI_SCALABLESTATICANALYSIS_CORE_SUPPORT_FORMATPROVIDERS_H

#include "tsuki/ScalableStaticAnalysis/Core/Model/BuildNamespace.h"
#include "tsuki/ScalableStaticAnalysis/Core/Model/EntityId.h"
#include "tsuki/ScalableStaticAnalysis/Core/Model/EntityLinkage.h"
#include "tsuki/ScalableStaticAnalysis/Core/Model/EntityName.h"
#include "tsuki/ScalableStaticAnalysis/Core/Model/SummaryName.h"
#include "tsuki/ScalableStaticAnalysis/Core/WholeProgramAnalysis/AnalysisName.h"
#include "llvm/Support/FormatProviders.h"
#include "llvm/Support/raw_ostream.h"

namespace llvm {

template <> struct format_provider<tsuki::ssaf::EntityId> {
  static void format(const tsuki::ssaf::EntityId &Val, raw_ostream &OS,
                     StringRef Style) {
    OS << Val;
  }
};

template <> struct format_provider<tsuki::ssaf::EntityLinkageType> {
  static void format(tsuki::ssaf::EntityLinkageType Val, raw_ostream &OS,
                     StringRef Style) {
    OS << Val;
  }
};

template <> struct format_provider<tsuki::ssaf::EntityLinkage> {
  static void format(tsuki::ssaf::EntityLinkage Val, raw_ostream &OS,
                     StringRef Style) {
    OS << Val;
  }
};

template <> struct format_provider<tsuki::ssaf::BuildNamespaceKind> {
  static void format(tsuki::ssaf::BuildNamespaceKind Val, raw_ostream &OS,
                     StringRef Style) {
    OS << Val;
  }
};

template <> struct format_provider<tsuki::ssaf::BuildNamespace> {
  static void format(const tsuki::ssaf::BuildNamespace &Val, raw_ostream &OS,
                     StringRef Style) {
    OS << Val;
  }
};

template <> struct format_provider<tsuki::ssaf::NestedBuildNamespace> {
  static void format(const tsuki::ssaf::NestedBuildNamespace &Val,
                     raw_ostream &OS, StringRef Style) {
    OS << Val;
  }
};

template <> struct format_provider<tsuki::ssaf::EntityName> {
  static void format(const tsuki::ssaf::EntityName &Val, raw_ostream &OS,
                     StringRef Style) {
    OS << Val;
  }
};

template <> struct format_provider<tsuki::ssaf::SummaryName> {
  static void format(const tsuki::ssaf::SummaryName &Val, raw_ostream &OS,
                     StringRef Style) {
    OS << Val;
  }
};

template <> struct format_provider<tsuki::ssaf::AnalysisName> {
  static void format(const tsuki::ssaf::AnalysisName &Val, raw_ostream &OS,
                     StringRef Style) {
    OS << Val;
  }
};

} // namespace llvm

#endif // LLVM_TSUKI_SCALABLESTATICANALYSIS_CORE_SUPPORT_FORMATPROVIDERS_H
