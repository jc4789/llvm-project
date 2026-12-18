//===- unittests/Lex/PPMemoryAllocationsTest.cpp - ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===--------------------------------------------------------------===//

#include "tsuki/Basic/Diagnostic.h"
#include "tsuki/Basic/DiagnosticOptions.h"
#include "tsuki/Basic/FileManager.h"
#include "tsuki/Basic/LangOptions.h"
#include "tsuki/Basic/SourceManager.h"
#include "tsuki/Basic/TargetInfo.h"
#include "tsuki/Basic/TargetOptions.h"
#include "tsuki/Lex/HeaderSearch.h"
#include "tsuki/Lex/HeaderSearchOptions.h"
#include "tsuki/Lex/ModuleLoader.h"
#include "tsuki/Lex/Preprocessor.h"
#include "tsuki/Lex/PreprocessorOptions.h"
#include "llvm/Support/Compiler.h"
#include "gtest/gtest.h"

using namespace tsuki;

namespace {

class PPMemoryAllocationsTest : public ::testing::Test {
protected:
  PPMemoryAllocationsTest()
      : FileMgr(FileMgrOpts),
        Diags(DiagnosticIDs::create(), DiagOpts, new IgnoringDiagConsumer()),
        SourceMgr(Diags, FileMgr), TargetOpts(new TargetOptions) {
    TargetOpts->Triple = "x86_64-apple-darwin11.1.0";
    Target = TargetInfo::CreateTargetInfo(Diags, *TargetOpts);
  }

  FileSystemOptions FileMgrOpts;
  FileManager FileMgr;
  DiagnosticOptions DiagOpts;
  DiagnosticsEngine Diags;
  SourceManager SourceMgr;
  LangOptions LangOpts;
  std::shared_ptr<TargetOptions> TargetOpts;
  IntrusiveRefCntPtr<TargetInfo> Target;
};

TEST_F(PPMemoryAllocationsTest, PPMacroDefinesAllocations) {
  std::string Source;
  size_t NumMacros = 1000000;
  {
    llvm::raw_string_ostream SourceOS(Source);

    // Create a combination of 1 or 3 token macros.
    for (size_t I = 0; I < NumMacros; ++I) {
      SourceOS << "#define MACRO_ID_" << I << " ";
      if ((I % 2) == 0)
        SourceOS << "(" << I << ")";
      else
        SourceOS << I;
      SourceOS << "\n";
    }
  }

  std::unique_ptr<llvm::MemoryBuffer> Buf =
      llvm::MemoryBuffer::getMemBuffer(Source);
  SourceMgr.setMainFileID(SourceMgr.createFileID(std::move(Buf)));

  HeaderSearchOptions HSOpts;
  TrivialModuleLoader ModLoader;
  HeaderSearch HeaderInfo(HSOpts, SourceMgr, Diags, LangOpts, Target.get());
  PreprocessorOptions PPOpts;
  Preprocessor PP(PPOpts, Diags, LangOpts, SourceMgr, HeaderInfo, ModLoader,
                  /*IILookup =*/nullptr,
                  /*OwnsHeaderSearch =*/false);
  PP.Initialize(*Target);
  PP.EnterMainSourceFile();

  PP.LexTokensUntilEOF();

  // Use the total slab memory held by the preprocessor's allocator as a proxy.
  // Over a million #defines the per-allocation slab overhead is negligible, so
  // this closely tracks the bytes requested for storing the macro information.
  size_t TotalMemory = PP.getPreprocessorAllocator().getTotalMemory();
  float BytesPerDefine = float(TotalMemory) / float(NumMacros);
  llvm::errs() << "Preprocessor allocator memory for " << NumMacros
               << " #define: " << TotalMemory << "\n";
  llvm::errs() << "Bytes per #define: " << BytesPerDefine << "\n";
  // On arm64-apple-macos, we get around 120 bytes per define.
  // Assume a reasonable upper bound based on that number that we don't want
  // to exceed when storing information about a macro #define with 1 or 3
  // tokens.
#if LLVM_ADDRESS_SANITIZER_BUILD
  EXPECT_LT(BytesPerDefine, 145.0f);
#else
  EXPECT_LT(BytesPerDefine, 130.0f);
#endif
}

} // anonymous namespace
