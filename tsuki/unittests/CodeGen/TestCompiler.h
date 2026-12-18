//=== unittests/CodeGen/TestCompiler.h - Match on the LLVM IR ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef TSUKI_UNITTESTS_CODEGEN_TESTCOMPILER_H
#define TSUKI_UNITTESTS_CODEGEN_TESTCOMPILER_H


#include "tsuki/AST/ASTConsumer.h"
#include "tsuki/Basic/TargetInfo.h"
#include "tsuki/Basic/TargetOptions.h"
#include "tsuki/CodeGen/ModuleBuilder.h"
#include "tsuki/Frontend/CompilerInstance.h"
#include "tsuki/Parse/ParseAST.h"

#include "llvm/IR/Constants.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/VirtualFileSystem.h"
#include "llvm/TargetParser/Host.h"

namespace llvm {

struct TestCompiler {
  LLVMContext Context;
  tsuki::CompilerInstance compiler;
  std::unique_ptr<tsuki::CodeGenerator> CG;
  llvm::Module *M = nullptr;
  unsigned PtrSize = 0;

  TestCompiler(tsuki::LangOptions LO,
               tsuki::CodeGenOptions CGO = tsuki::CodeGenOptions()) {
    compiler.getLangOpts() = LO;
    compiler.getCodeGenOpts() = CGO;
    compiler.setVirtualFileSystem(llvm::vfs::getRealFileSystem());
    compiler.createDiagnostics();

    std::string TrStr = llvm::Triple::normalize(llvm::sys::getProcessTriple());
    llvm::Triple Tr(TrStr);
    Tr.setOS(Triple::Linux);
    Tr.setVendor(Triple::VendorType::UnknownVendor);
    Tr.setEnvironment(Triple::EnvironmentType::UnknownEnvironment);
    compiler.getTargetOpts().Triple = Tr.getTriple();
    compiler.setTarget(tsuki::TargetInfo::CreateTargetInfo(
        compiler.getDiagnostics(), compiler.getTargetOpts()));

    const tsuki::TargetInfo &TInfo = compiler.getTarget();
    PtrSize = TInfo.getPointerWidth(tsuki::LangAS::Default) / 8;

    compiler.createFileManager();
    compiler.createSourceManager();
    compiler.createPreprocessor(tsuki::TU_Prefix);

    compiler.createASTContext();

    CG = CreateLLVMCodeGen(compiler, "main-module", Context);
  }

  void init(const char *TestProgram,
            std::unique_ptr<tsuki::ASTConsumer> Consumer = nullptr) {
    if (!Consumer)
      Consumer = std::move(CG);

    compiler.setASTConsumer(std::move(Consumer));

    compiler.createSema(tsuki::TU_Prefix, nullptr);

    tsuki::SourceManager &sm = compiler.getSourceManager();
    sm.setMainFileID(sm.createFileID(
        llvm::MemoryBuffer::getMemBuffer(TestProgram), tsuki::SrcMgr::C_User));
  }

  const BasicBlock *compile() {
    tsuki::ParseAST(compiler.getSema(), false, false);
    M =
      static_cast<tsuki::CodeGenerator&>(compiler.getASTConsumer()).GetModule();

    // Do not expect more than one function definition.
    auto FuncPtr = M->begin();
    for (; FuncPtr != M->end(); ++FuncPtr)
      if (!FuncPtr->isDeclaration())
        break;
    assert(FuncPtr != M->end());
    const llvm::Function &Func = *FuncPtr;
    ++FuncPtr;
    for (; FuncPtr != M->end(); ++FuncPtr)
      if (!FuncPtr->isDeclaration())
        break;
    assert(FuncPtr == M->end());

    // The function must consist of single basic block.
    auto BBPtr = Func.begin();
    assert(Func.begin() != Func.end());
    const BasicBlock &BB = *BBPtr;
    ++BBPtr;
    assert(BBPtr == Func.end());

    return &BB;
  }
};

} // namespace llvm
#endif // TSUKI_UNITTESTS_CODEGEN_TESTCOMPILER_H
