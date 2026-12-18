//===-- Mapper.h - TsukiDoc Mapper ------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the Mapper piece of the tsuki-doc tool. It implements
// a RecursiveASTVisitor to look at each declaration and populate the info
// into the internal representation. Each seen declaration is serialized to
// to bitcode and written out to the ExecutionContext as a KV pair where the
// key is the declaration's USR and the value is the serialized bitcode.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_DOC_MAPPER_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_DOC_MAPPER_H

#include "Representation.h"
#include "tsuki/AST/RecursiveASTVisitor.h"

using namespace tsuki::comments;
using namespace tsuki::tooling;

namespace tsuki {
namespace doc {

class MapASTVisitor : public tsuki::RecursiveASTVisitor<MapASTVisitor>,
                      public ASTConsumer {
public:
  explicit MapASTVisitor(ASTContext *Ctx, TsukiDocContext CDCtx)
      : CDCtx(CDCtx) {}

  void HandleTranslationUnit(ASTContext &Context) override;
  bool VisitNamespaceDecl(const NamespaceDecl *D);
  bool VisitRecordDecl(const RecordDecl *D);
  bool VisitEnumDecl(const EnumDecl *D);
  bool VisitCXXMethodDecl(const CXXMethodDecl *D);
  bool VisitFunctionDecl(const FunctionDecl *D);
  bool VisitTypedefDecl(const TypedefDecl *D);
  bool VisitTypeAliasDecl(const TypeAliasDecl *D);
  bool VisitConceptDecl(const ConceptDecl *D);
  bool VisitVarDecl(const VarDecl *D);

private:
  template <typename T> bool mapDecl(const T *D, bool IsDefinition);

  int getLine(const NamedDecl *D, const ASTContext &Context) const;

  Location getDeclLocation(const NamedDecl *D) const;

  llvm::SmallString<128> getFile(const NamedDecl *D, const ASTContext &Context,
                                 StringRef RootDir,
                                 bool &IsFileInRootDir) const;
  comments::FullComment *getComment(const NamedDecl *D,
                                    const ASTContext &Context) const;

  TsukiDocContext CDCtx;
};

} // namespace doc
} // namespace tsuki

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_DOC_MAPPER_H
