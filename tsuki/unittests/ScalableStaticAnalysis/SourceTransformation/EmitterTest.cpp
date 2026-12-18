//===- EmitterTest.cpp ----------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "tsuki/Basic/Sarif.h"
#include "tsuki/Basic/SourceLocation.h"
#include "tsuki/ScalableStaticAnalysis/SourceTransformation/SourceEditEmitter.h"
#include "tsuki/ScalableStaticAnalysis/SourceTransformation/TransformationReportEmitter.h"
#include "gtest/gtest.h"
#include <vector>

using namespace llvm;
using namespace tsuki;
using namespace ssaf;

namespace {

class RecordingEditEmitter : public SourceEditEmitter {
public:
  std::vector<tsuki::tooling::Replacement> Replacements;

  void addReplacement(tsuki::tooling::Replacement R) override {
    Replacements.push_back(std::move(R));
  }
};

class RecordingReportEmitter : public TransformationReportEmitter {
public:
  struct Entry {
    std::string RuleId;
    tsuki::SarifResultLevel Level;
    tsuki::CharSourceRange Range;
    std::string Message;
  };
  std::vector<Entry> Results;

  void addResult(StringRef RuleId, tsuki::SarifResultLevel Level,
                 tsuki::CharSourceRange Range, StringRef Message) override {
    Results.push_back({RuleId.str(), Level, Range, Message.str()});
  }
};

TEST(SourceEditEmitterTest, AccumulatesInOrder) {
  RecordingEditEmitter E;
  E.addReplacement(tsuki::tooling::Replacement("a.cpp", 0, 0, "// 1"));
  E.addReplacement(tsuki::tooling::Replacement("a.cpp", 10, 0, "// 2"));
  ASSERT_EQ(E.Replacements.size(), 2u);
  EXPECT_EQ(E.Replacements[0].getReplacementText(), "// 1");
  EXPECT_EQ(E.Replacements[1].getReplacementText(), "// 2");
  EXPECT_EQ(E.Replacements[0].getOffset(), 0u);
  EXPECT_EQ(E.Replacements[1].getOffset(), 10u);
}

TEST(TransformationReportEmitterTest, AccumulatesInOrder) {
  RecordingReportEmitter R;
  R.addResult("rule-a", tsuki::SarifResultLevel::Note, tsuki::CharSourceRange{},
              "first");
  R.addResult("rule-b", tsuki::SarifResultLevel::Warning,
              tsuki::CharSourceRange{}, "second");
  ASSERT_EQ(R.Results.size(), 2u);
  EXPECT_EQ(R.Results[0].RuleId, "rule-a");
  EXPECT_EQ(R.Results[0].Level, tsuki::SarifResultLevel::Note);
  EXPECT_EQ(R.Results[0].Message, "first");
  EXPECT_EQ(R.Results[1].RuleId, "rule-b");
  EXPECT_EQ(R.Results[1].Level, tsuki::SarifResultLevel::Warning);
  EXPECT_EQ(R.Results[1].Message, "second");
}

TEST(TransformationReportEmitterTest, AcceptsInvalidRange) {
  RecordingReportEmitter R;
  R.addResult("rule", tsuki::SarifResultLevel::Note, tsuki::CharSourceRange{},
              "no-location");
  ASSERT_EQ(R.Results.size(), 1u);
  EXPECT_FALSE(R.Results[0].Range.isValid());
}

} // namespace
