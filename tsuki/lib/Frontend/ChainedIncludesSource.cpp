//===- ChainedIncludesSource.cpp - Chained PCHs in Memory -------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  This file defines the ChainedIncludesSource class, which converts headers
//  to chained PCHs in memory, mainly used for testing.
//
//===----------------------------------------------------------------------===//

#include "tsuki/Basic/Builtins.h"
#include "tsuki/Basic/TargetInfo.h"
#include "tsuki/Frontend/ASTUnit.h"
#include "tsuki/Frontend/CompilerInstance.h"
#include "tsuki/Frontend/TextDiagnosticPrinter.h"
#include "tsuki/Lex/Preprocessor.h"
#include "tsuki/Lex/PreprocessorOptions.h"
#include "tsuki/Parse/ParseAST.h"
#include "tsuki/Sema/MultiplexExternalSemaSource.h"
#include "tsuki/Serialization/ASTReader.h"
#include "tsuki/Serialization/ASTWriter.h"
#include "tsuki/Serialization/InMemoryModuleCache.h"
#include "tsuki/Serialization/ModuleCache.h"
#include "llvm/Support/MemoryBuffer.h"

using namespace tsuki;

namespace {
class ChainedIncludesSource : public ExternalSemaSource {
public:
  ChainedIncludesSource(std::vector<std::unique_ptr<CompilerInstance>> CIs)
      : CIs(std::move(CIs)) {}

protected:
  //===--------------------------------------------------------------------===//
  // ExternalASTSource interface.
  //===--------------------------------------------------------------------===//

  /// Return the amount of memory used by memory buffers, breaking down
  /// by heap-backed versus mmap'ed memory.
  void getMemoryBufferSizes(MemoryBufferSizes &sizes) const override {
    for (unsigned i = 0, e = CIs.size(); i != e; ++i) {
      if (const ExternalASTSource *eSrc =
          CIs[i]->getASTContext().getExternalSource()) {
        eSrc->getMemoryBufferSizes(sizes);
      }
    }
  }

private:
  std::vector<std::unique_ptr<CompilerInstance>> CIs;
};
} // end anonymous namespace

static llvm::IntrusiveRefCntPtr<ASTReader>
createASTReader(CompilerInstance &CI, StringRef pchFile,
                SmallVectorImpl<std::unique_ptr<llvm::MemoryBuffer>> &MemBufs,
                SmallVectorImpl<std::string> &bufNames,
                ASTDeserializationListener *deserialListener = nullptr) {
  Preprocessor &PP = CI.getPreprocessor();
  auto Reader = llvm::makeIntrusiveRefCnt<ASTReader>(
      PP, CI.getModuleCache(), &CI.getASTContext(), CI.getPCHContainerReader(),
      CI.getCodeGenOpts(),
      /*Extensions=*/ArrayRef<std::shared_ptr<ModuleFileExtension>>(),
      /*isysroot=*/"", DisableValidationForModuleKind::PCH);
  for (unsigned ti = 0; ti < bufNames.size(); ++ti) {
    off_t MemBufSize = MemBufs[ti]->getBufferSize();
    CI.getModuleCache().getInMemoryModuleCache().addBuiltPCM(
        bufNames[ti], std::move(MemBufs[ti]), MemBufSize, /*ModTime=*/0);
  }
  Reader->setDeserializationListener(deserialListener);
  switch (Reader->ReadAST(ModuleFileName::makeInMemory(pchFile),
                          serialization::MK_PCH, SourceLocation(),
                          ASTReader::ARR_None)) {
  case ASTReader::Success:
    // Set the predefines buffer as suggested by the PCH reader.
    PP.setPredefines(Reader->getSuggestedPredefines());
    return Reader;

  case ASTReader::Failure:
  case ASTReader::Missing:
  case ASTReader::OutOfDate:
  case ASTReader::VersionMismatch:
  case ASTReader::ConfigurationMismatch:
  case ASTReader::HadErrors:
    break;
  }
  return nullptr;
}

IntrusiveRefCntPtr<ExternalSemaSource>
tsuki::createChainedIncludesSource(CompilerInstance &CI,
                                   IntrusiveRefCntPtr<ASTReader> &OutReader) {

  std::vector<std::string> &includes = CI.getPreprocessorOpts().ChainedIncludes;
  assert(!includes.empty() && "No '-chain-include' in options!");

  std::vector<std::unique_ptr<CompilerInstance>> CIs;
  InputKind IK = CI.getFrontendOpts().Inputs[0].getKind();

  SmallVector<std::unique_ptr<llvm::MemoryBuffer>, 4> SerialBufs;
  SmallVector<std::string, 4> serialBufNames;

  for (unsigned i = 0, e = includes.size(); i != e; ++i) {
    bool firstInclude = (i == 0);
    std::unique_ptr<CompilerInvocation> CInvok;
    CInvok.reset(new CompilerInvocation(CI.getInvocation()));

    CInvok->getPreprocessorOpts().ChainedIncludes.clear();
    CInvok->getPreprocessorOpts().ImplicitPCHInclude.clear();
    CInvok->getPreprocessorOpts().DisablePCHOrModuleValidation =
        DisableValidationForModuleKind::PCH;
    CInvok->getPreprocessorOpts().Includes.clear();
    CInvok->getPreprocessorOpts().MacroIncludes.clear();
    CInvok->getPreprocessorOpts().Macros.clear();

    CInvok->getFrontendOpts().Inputs.clear();
    FrontendInputFile InputFile(includes[i], IK);
    CInvok->getFrontendOpts().Inputs.push_back(InputFile);

    TextDiagnosticPrinter *DiagClient =
        new TextDiagnosticPrinter(llvm::errs(), CI.getDiagnosticOpts());
    auto Diags = llvm::makeIntrusiveRefCnt<DiagnosticsEngine>(
        DiagnosticIDs::create(), CI.getDiagnosticOpts(), DiagClient);

    auto Tsuki = std::make_unique<CompilerInstance>(
        std::move(CInvok), CI.getPCHContainerOperations());
    // Inherit the VFS as-is: code below does not make changes to the VFS or to
    // the VFS-affecting options.
    Tsuki->setVirtualFileSystem(CI.getVirtualFileSystemPtr());
    Tsuki->setDiagnostics(Diags);
    Tsuki->setTarget(TargetInfo::CreateTargetInfo(
        Tsuki->getDiagnostics(), Tsuki->getInvocation().getTargetOpts()));
    Tsuki->createFileManager();
    Tsuki->createSourceManager();
    Tsuki->createPreprocessor(TU_Prefix);
    Tsuki->getDiagnosticClient().BeginSourceFile(Tsuki->getLangOpts(),
                                                 &Tsuki->getPreprocessor());
    Tsuki->createASTContext();

    auto Buffer = std::make_shared<PCHBuffer>();
    ArrayRef<std::shared_ptr<ModuleFileExtension>> Extensions;
    auto consumer = std::make_unique<PCHGenerator>(
        Tsuki->getPreprocessor(), Tsuki->getModuleCache(), "-", /*isysroot=*/"",
        Buffer, Tsuki->getCodeGenOpts(), Extensions,
        /*AllowASTWithErrors=*/true);
    Tsuki->getASTContext().setASTMutationListener(
                                            consumer->GetASTMutationListener());
    Tsuki->setASTConsumer(std::move(consumer));
    Tsuki->createSema(TU_Prefix, nullptr);

    if (firstInclude) {
      Preprocessor &PP = Tsuki->getPreprocessor();
      PP.getBuiltinInfo().initializeBuiltins(PP.getIdentifierTable(),
                                             PP.getLangOpts());
    } else {
      assert(!SerialBufs.empty());
      SmallVector<std::unique_ptr<llvm::MemoryBuffer>, 4> Bufs;
      // TODO: Pass through the existing MemoryBuffer instances instead of
      // allocating new ones.
      for (auto &SB : SerialBufs)
        Bufs.push_back(llvm::MemoryBuffer::getMemBuffer(SB->getBuffer()));
      std::string pchName = includes[i-1];
      llvm::raw_string_ostream os(pchName);
      os << ".pch" << i-1;
      serialBufNames.push_back(pchName);

      IntrusiveRefCntPtr<ASTReader> Reader;
      Reader = createASTReader(
          *Tsuki, pchName, Bufs, serialBufNames,
          Tsuki->getASTConsumer().GetASTDeserializationListener());
      if (!Reader)
        return nullptr;
      Tsuki->setASTReader(Reader);
      Tsuki->getASTContext().setExternalSource(Reader);
    }

    if (!Tsuki->InitializeSourceManager(InputFile))
      return nullptr;

    ParseAST(Tsuki->getSema());
    Tsuki->getDiagnosticClient().EndSourceFile();
    assert(Buffer->IsComplete && "serialization did not complete");
    auto &serialAST = Buffer->Data;
    SerialBufs.push_back(llvm::MemoryBuffer::getMemBufferCopy(
        StringRef(serialAST.data(), serialAST.size())));
    serialAST.clear();
    CIs.push_back(std::move(Tsuki));
  }

  assert(!SerialBufs.empty());
  std::string pchName = includes.back() + ".pch-final";
  serialBufNames.push_back(pchName);
  OutReader = createASTReader(CI, pchName, SerialBufs, serialBufNames);
  if (!OutReader)
    return nullptr;

  auto ChainedSrc =
      llvm::makeIntrusiveRefCnt<ChainedIncludesSource>(std::move(CIs));
  return llvm::makeIntrusiveRefCnt<MultiplexExternalSemaSource>(
      std::move(ChainedSrc), OutReader);
}
