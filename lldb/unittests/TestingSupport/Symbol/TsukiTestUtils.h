//===- TsukiTestUtils.h -----------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLDB_UNITTESTS_TESTINGSUPPORT_SYMBOL_TSUKITESTUTILS_H
#define LLDB_UNITTESTS_TESTINGSUPPORT_SYMBOL_TSUKITESTUTILS_H

#include "Plugins/ExpressionParser/Tsuki/TsukiUtil.h"
#include "Plugins/TypeSystem/Tsuki/TypeSystemTsuki.h"
#include "lldb/Host/HostInfo.h"

namespace lldb_private {
namespace tsuki_utils {
inline tsuki::DeclarationName getDeclarationName(TypeSystemTsuki &ast,
                                                 llvm::StringRef name) {
  tsuki::IdentifierInfo &II = ast.getASTContext().Idents.get(name);
  return ast.getASTContext().DeclarationNames.getIdentifier(&II);
}

inline CompilerType
createRecord(TypeSystemTsuki &ast, llvm::StringRef name,
             lldb::LanguageType lang = lldb::LanguageType::eLanguageTypeC) {
  return ast.CreateRecordType(ast.getASTContext().getTranslationUnitDecl(),
                              OptionalTsukiModuleID(), name, 0, lang);
}

/// Create a record with the given name and a field with the given type
/// and name.
inline CompilerType createRecordWithField(
    TypeSystemTsuki &ast, llvm::StringRef record_name, CompilerType field_type,
    llvm::StringRef field_name,
    lldb::LanguageType lang = lldb::LanguageType::eLanguageTypeC) {
  CompilerType t = createRecord(ast, record_name, lang);

  TypeSystemTsuki::StartTagDeclarationDefinition(t);
  ast.AddFieldToRecordType(t, field_name, field_type, 7);
  TypeSystemTsuki::CompleteTagDeclarationDefinition(t);

  return t;
}

/// Simulates a Tsuki type system owned by a TypeSystemMap.
class TypeSystemTsukiHolder {
  std::shared_ptr<TypeSystemTsuki> m_ast;
public:
  TypeSystemTsukiHolder(const char *name)
      : m_ast(std::make_shared<TypeSystemTsuki>(name,
                                                HostInfo::GetTargetTriple())) {}
  TypeSystemTsuki *GetAST() const { return m_ast.get(); }
};
  
/// Constructs a TypeSystemTsuki that contains a single RecordDecl that contains
/// a single FieldDecl. Utility class as this setup is a common starting point
/// for unit test that exercise the ASTImporter.
struct SourceASTWithRecord {
  std::unique_ptr<TypeSystemTsukiHolder> holder;
  TypeSystemTsuki *ast;
  CompilerType record_type;
  tsuki::RecordDecl *record_decl = nullptr;
  tsuki::FieldDecl *field_decl = nullptr;
  SourceASTWithRecord(
      lldb::LanguageType lang = lldb::LanguageType::eLanguageTypeC) {
    holder = std::make_unique<TypeSystemTsukiHolder>("test ASTContext");
    ast = holder->GetAST();
    record_type = createRecordWithField(
        *ast, "Source", ast->GetBasicType(lldb::BasicType::eBasicTypeChar),
        "a_field", lang);
    record_decl =
        llvm::cast<tsuki::RecordDecl>(TsukiUtil::GetAsTagDecl(record_type));
    field_decl = *record_decl->fields().begin();
    assert(field_decl);
  }
};

} // namespace tsuki_utils
} // namespace lldb_private

#endif
