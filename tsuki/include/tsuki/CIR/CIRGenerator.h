//===- CIRGenerator.h - CIR Generation from Tsuki AST ---------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file declares a simple interface to perform CIR generation from Tsuki
// AST
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_CIR_CIRGENERATOR_H
#define LLVM_TSUKI_CIR_CIRGENERATOR_H

#include "tsuki/AST/ASTConsumer.h"
#include "tsuki/Basic/CodeGenOptions.h"

#include "llvm/ADT/IntrusiveRefCntPtr.h"
#include "llvm/Support/VirtualFileSystem.h"

#include <memory>

namespace tsuki {
class DeclGroupRef;
class DiagnosticsEngine;
namespace CIRGen {
class CIRGenModule;
} // namespace CIRGen
} // namespace tsuki

namespace mlir {
class MLIRContext;
} // namespace mlir
namespace cir {
class CIRGenerator : public tsuki::ASTConsumer {
  virtual void anchor();
  tsuki::DiagnosticsEngine &diags;
  tsuki::ASTContext *astContext;
  // Only used for debug info.
  llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem> fs;

  const tsuki::CodeGenOptions &codeGenOpts;

  unsigned handlingTopLevelDecls;

  /// Use this when emitting decls to block re-entrant decl emission. It will
  /// emit all deferred decls on scope exit. Set EmitDeferred to false if decl
  /// emission must be deferred longer, like at the end of a tag definition.
  struct HandlingTopLevelDeclRAII {
    CIRGenerator &self;
    bool emitDeferred;
    HandlingTopLevelDeclRAII(CIRGenerator &self, bool emitDeferred = true)
        : self{self}, emitDeferred{emitDeferred} {
      ++self.handlingTopLevelDecls;
    }
    ~HandlingTopLevelDeclRAII() {
      unsigned Level = --self.handlingTopLevelDecls;
      if (Level == 0 && emitDeferred)
        self.emitDeferredDecls();
    }
  };

protected:
  std::unique_ptr<mlir::MLIRContext> mlirContext;
  std::unique_ptr<tsuki::CIRGen::CIRGenModule> cgm;

private:
  llvm::SmallVector<tsuki::FunctionDecl *, 8> deferredInlineMemberFuncDefs;

public:
  CIRGenerator(tsuki::DiagnosticsEngine &diags,
               llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem> fs,
               const tsuki::CodeGenOptions &cgo);
  ~CIRGenerator() override;
  void Initialize(tsuki::ASTContext &astContext) override;
  bool HandleTopLevelDecl(tsuki::DeclGroupRef group) override;
  void HandleTranslationUnit(tsuki::ASTContext &astContext) override;
  void HandleInlineFunctionDefinition(tsuki::FunctionDecl *d) override;
  void HandleTagDeclDefinition(tsuki::TagDecl *d) override;
  void HandleTagDeclRequiredDefinition(const tsuki::TagDecl *D) override;
  void HandleCXXStaticMemberVarInstantiation(tsuki::VarDecl *D) override;
  void
  HandleOpenACCRoutineReference(const tsuki::FunctionDecl *FD,
                                const tsuki::OpenACCRoutineDecl *RD) override;
  void CompleteTentativeDefinition(tsuki::VarDecl *d) override;
  void HandleVTable(tsuki::CXXRecordDecl *rd) override;

  mlir::ModuleOp getModule() const;
  mlir::MLIRContext &getMLIRContext() { return *mlirContext; };
  const mlir::MLIRContext &getMLIRContext() const { return *mlirContext; };

  bool verifyModule() const;

  void emitDeferredDecls();
};

} // namespace cir

#endif // LLVM_TSUKI_CIR_CIRGENERATOR_H
