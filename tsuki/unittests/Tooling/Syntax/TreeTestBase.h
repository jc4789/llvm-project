//===- TreeTestBase.h -----------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file provides the test infrastructure for syntax trees.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_UNITTESTS_TOOLING_SYNTAX_TREETESTBASE_H
#define LLVM_TSUKI_UNITTESTS_TOOLING_SYNTAX_TREETESTBASE_H

#include "tsuki/Basic/LLVM.h"
#include "tsuki/Frontend/CompilerInvocation.h"
#include "tsuki/Testing/TestTsukiConfig.h"
#include "tsuki/Tooling/Syntax/Nodes.h"
#include "tsuki/Tooling/Syntax/TokenBufferTokenManager.h"
#include "tsuki/Tooling/Syntax/Tokens.h"
#include "tsuki/Tooling/Syntax/Tree.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/ScopedPrinter.h"
#include "llvm/Testing/Annotations/Annotations.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

namespace tsuki {
namespace syntax {
class SyntaxTreeTest : public ::testing::Test,
                       public ::testing::WithParamInterface<TestTsukiConfig> {
protected:
  // Build a syntax tree for the code.
  TranslationUnit *buildTree(StringRef Code,
                             const TestTsukiConfig &TsukiConfig);

  /// Finds the deepest node in the tree that covers exactly \p R.
  /// FIXME: implement this efficiently and move to public syntax tree API.
  syntax::Node *nodeByRange(llvm::Annotations::Range R, syntax::Node *Root);

  // Data fields.
  DiagnosticOptions DiagOpts;
  IntrusiveRefCntPtr<DiagnosticsEngine> Diags =
      llvm::makeIntrusiveRefCnt<DiagnosticsEngine>(DiagnosticIDs::create(),
                                                   DiagOpts);
  IntrusiveRefCntPtr<llvm::vfs::InMemoryFileSystem> FS =
      llvm::makeIntrusiveRefCnt<llvm::vfs::InMemoryFileSystem>();
  IntrusiveRefCntPtr<FileManager> FileMgr =
      llvm::makeIntrusiveRefCnt<FileManager>(FileSystemOptions(), FS);
  IntrusiveRefCntPtr<SourceManager> SourceMgr =
      llvm::makeIntrusiveRefCnt<SourceManager>(*Diags, *FileMgr);
  std::shared_ptr<CompilerInvocation> Invocation;
  // Set after calling buildTree().
  std::unique_ptr<syntax::TokenBuffer> TB;
  std::unique_ptr<syntax::TokenBufferTokenManager> TM;
  std::unique_ptr<syntax::Arena> Arena;
};

std::vector<TestTsukiConfig> allTestTsukiConfigs();

MATCHER_P(role, R, "") {
  if (arg.getRole() == R)
    return true;
  *result_listener << "role is " << llvm::to_string(arg.getRole());
  return false;
}

} // namespace syntax
} // namespace tsuki
#endif // LLVM_TSUKI_UNITTESTS_TOOLING_SYNTAX_TREETESTBASE_H
