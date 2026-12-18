//===- TestFixture.h --------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_UNITTESTS_SCALABLESTATICANALYSIS_TESTFIXTURE_H
#define LLVM_TSUKI_UNITTESTS_SCALABLESTATICANALYSIS_TESTFIXTURE_H

#include "tsuki/ScalableStaticAnalysis/Core/EntityLinker/LUSummary.h"
#include "tsuki/ScalableStaticAnalysis/Core/EntityLinker/LUSummaryEncoding.h"
#include "tsuki/ScalableStaticAnalysis/Core/EntityLinker/MultiArchSharedLibrary.h"
#include "tsuki/ScalableStaticAnalysis/Core/EntityLinker/MultiArchStaticLibrary.h"
#include "tsuki/ScalableStaticAnalysis/Core/EntityLinker/StaticLibrary.h"
#include "tsuki/ScalableStaticAnalysis/Core/EntityLinker/TUSummaryEncoding.h"
#include "tsuki/ScalableStaticAnalysis/Core/Model/BuildNamespace.h"
#include "tsuki/ScalableStaticAnalysis/Core/Model/EntityId.h"
#include "tsuki/ScalableStaticAnalysis/Core/Model/EntityIdTable.h"
#include "tsuki/ScalableStaticAnalysis/Core/Model/EntityLinkage.h"
#include "tsuki/ScalableStaticAnalysis/Core/Model/EntityName.h"
#include "tsuki/ScalableStaticAnalysis/Core/Model/SummaryName.h"
#include "tsuki/ScalableStaticAnalysis/Core/TUSummary/TUSummary.h"
#include "tsuki/ScalableStaticAnalysis/Core/WholeProgramAnalysis/WPASuite.h"
#include "gtest/gtest.h"
#include <iosfwd>

namespace tsuki::ssaf {

class TestFixture : public ::testing::Test {
protected:
  static WPASuite makeWPASuite() { return WPASuite(); }

#define FIELD(CLASS, FIELD_NAME)                                               \
  static const auto &get##FIELD_NAME(const CLASS &X) { return X.FIELD_NAME; }  \
  static auto &get##FIELD_NAME(CLASS &X) { return X.FIELD_NAME; }
#include "tsuki/ScalableStaticAnalysis/Core/Model/PrivateFieldNames.def"
};

void PrintTo(const BuildNamespace &BN, std::ostream *OS);
void PrintTo(const EntityId &E, std::ostream *OS);
void PrintTo(const EntityLinkage &EL, std::ostream *OS);
void PrintTo(const EntityName &EN, std::ostream *OS);
void PrintTo(const NestedBuildNamespace &NBN, std::ostream *OS);
void PrintTo(const SummaryName &N, std::ostream *OS);

} // namespace tsuki::ssaf

#endif // LLVM_TSUKI_UNITTESTS_SCALABLESTATICANALYSIS_TESTFIXTURE_H
