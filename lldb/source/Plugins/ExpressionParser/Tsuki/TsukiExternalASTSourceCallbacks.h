//===-- TsukiExternalASTSourceCallbacks.h -----------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLDB_SOURCE_PLUGINS_EXPRESSIONPARSER_TSUKI_TSUKIEXTERNALASTSOURCECALLBACKS_H
#define LLDB_SOURCE_PLUGINS_EXPRESSIONPARSER_TSUKI_TSUKIEXTERNALASTSOURCECALLBACKS_H

#include "Plugins/TypeSystem/Tsuki/TypeSystemTsuki.h"
#include "tsuki/Basic/ASTSourceDescriptor.h"
#include <optional>

namespace tsuki {

class Module;

} // namespace tsuki

namespace lldb_private {

class TsukiExternalASTSourceCallbacks : public tsuki::ExternalASTSource {
  /// LLVM RTTI support.
  static char ID;

public:
  /// LLVM RTTI support.
  bool isA(const void *ClassID) const override { return ClassID == &ID; }
  static bool classof(const tsuki::ExternalASTSource *s) { return s->isA(&ID); }

  TsukiExternalASTSourceCallbacks(TypeSystemTsuki &ast) : m_ast(ast) {}

  void FindExternalLexicalDecls(
      const tsuki::DeclContext *DC,
      llvm::function_ref<bool(tsuki::Decl::Kind)> IsKindWeWant,
      llvm::SmallVectorImpl<tsuki::Decl *> &Result) override;

  bool
  FindExternalVisibleDeclsByName(const tsuki::DeclContext *DC,
                                 tsuki::DeclarationName Name,
                                 const tsuki::DeclContext *OriginalDC) override;

  void CompleteType(tsuki::TagDecl *tag_decl) override;

  void CompleteType(tsuki::ObjCInterfaceDecl *objc_decl) override;

  bool layoutRecordType(
      const tsuki::RecordDecl *Record, uint64_t &Size, uint64_t &Alignment,
      llvm::DenseMap<const tsuki::FieldDecl *, uint64_t> &FieldOffsets,
      llvm::DenseMap<const tsuki::CXXRecordDecl *, tsuki::CharUnits>
          &BaseOffsets,
      llvm::DenseMap<const tsuki::CXXRecordDecl *, tsuki::CharUnits>
          &VirtualBaseOffsets) override;

  TypeSystemTsuki &GetTypeSystem() const { return m_ast; }

  /// Module-related methods.
  /// \{
  std::optional<tsuki::ASTSourceDescriptor>
  getSourceDescriptor(unsigned ID) override;
  tsuki::Module *getModule(unsigned ID) override;
  OptionalTsukiModuleID RegisterModule(tsuki::Module *module);
  OptionalTsukiModuleID GetIDForModule(tsuki::Module *module);
  /// \}
private:
  TypeSystemTsuki &m_ast;
  std::vector<tsuki::Module *> m_modules;
  llvm::DenseMap<tsuki::Module *, unsigned> m_ids;
};

} // namespace lldb_private

#endif // LLDB_SOURCE_PLUGINS_EXPRESSIONPARSER_TSUKI_TSUKIEXTERNALASTSOURCECALLBACKS_H
