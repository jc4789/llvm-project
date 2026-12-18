//===- unittests/AST/DeclBaseTest.cpp --- Declaration tests----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Unit tests for Decl class in the AST.
//
//===----------------------------------------------------------------------===//

#include "tsuki/AST/DeclBase.h"
#include "tsuki/AST/ASTContext.h"
#include "tsuki/AST/DeclCXX.h"
#include "tsuki/AST/Type.h"
#include "tsuki/ASTMatchers/ASTMatchFinder.h"
#include "tsuki/ASTMatchers/ASTMatchers.h"
#include "tsuki/Basic/LLVM.h"
#include "tsuki/Tooling/Tooling.h"
#include "gtest/gtest.h"

using ::tsuki::BindingDecl;
using ::tsuki::ast_matchers::bindingDecl;
using ::tsuki::ast_matchers::hasName;
using ::tsuki::ast_matchers::match;
using ::tsuki::ast_matchers::selectFirst;

TEST(DeclGetFunctionType, BindingDecl) {
  llvm::StringRef Code = R"cpp(
    template <typename A, typename B>
    struct Pair {
      A AnA;
      B AB;
    };

    void target(int *i) {
      Pair<void (*)(int *), bool> P;
      auto [FunctionPointer, B] = P;
      FunctionPointer(i);
    }
  )cpp";

  auto AST =
      tsuki::tooling::buildASTFromCodeWithArgs(Code, /*Args=*/{"-std=c++20"});
  tsuki::ASTContext &Ctx = AST->getASTContext();

  auto *BD = selectFirst<tsuki::BindingDecl>(
      "FunctionPointer",
      match(bindingDecl(hasName("FunctionPointer")).bind("FunctionPointer"),
            Ctx));
  ASSERT_NE(BD, nullptr);

  EXPECT_NE(BD->getFunctionType(), nullptr);

  // Emulate a call before the BindingDecl has a bound type.
  const_cast<tsuki::BindingDecl *>(BD)->setBinding(tsuki::QualType(), nullptr);
  EXPECT_EQ(BD->getFunctionType(), nullptr);
}
