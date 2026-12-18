//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLDB_SOURCE_PLUGINS_SYMBOLFILE_NATIVEPDB_PDBASTBUILDERTSUKI_H
#define LLDB_SOURCE_PLUGINS_SYMBOLFILE_NATIVEPDB_PDBASTBUILDERTSUKI_H

#include "PdbAstBuilder.h"

#include "Plugins/ExpressionParser/Tsuki/TsukiASTImporter.h"

#include "llvm/ADT/DenseMap.h"
#include "llvm/DebugInfo/CodeView/CVRecord.h"
#include "llvm/Support/Threading.h"

namespace tsuki {
class TagDecl;
class DeclContext;
class Decl;
class QualType;
class FunctionDecl;
class NamespaceDecl;
class BlockDecl;
class VarDecl;
} // namespace tsuki

namespace llvm {
namespace codeview {
class PointerRecord;
class ModifierRecord;
class ArrayRecord;
class TagRecord;
class EnumRecord;
enum class CallingConvention : uint8_t;
} // namespace codeview
} // namespace llvm

namespace lldb_private {
namespace npdb {

struct DeclStatus {
  DeclStatus() = default;
  DeclStatus(lldb::user_id_t uid, bool resolved)
      : uid(uid), resolved(resolved) {}
  lldb::user_id_t uid = 0;
  bool resolved = false;
};

class PdbAstBuilderTsuki : public PdbAstBuilder {
public:
  PdbAstBuilderTsuki(TypeSystemTsuki &tsuki);

  CompilerDecl GetOrCreateDeclForUid(PdbSymUid uid) override;
  CompilerDeclContext GetOrCreateDeclContextForUid(PdbSymUid uid) override;
  CompilerDeclContext GetParentDeclContext(PdbSymUid uid) override;

  void EnsureFunction(PdbCompilandSymId func_id) override;
  void EnsureInlinedFunction(PdbCompilandSymId inlinesite_id) override;
  void EnsureBlock(PdbCompilandSymId block_id) override;
  void EnsureVariable(PdbCompilandSymId scope_id,
                      PdbCompilandSymId var_id) override;
  void EnsureVariable(PdbGlobalSymId var_id) override;

  CompilerType GetOrCreateType(PdbTypeSymId type) override;
  CompilerType GetOrCreateTypedefType(PdbGlobalSymId id) override;
  bool CompleteType(CompilerType ct) override;

  void ParseDeclsForContext(CompilerDeclContext context) override;

  CompilerDeclContext FindNamespaceDecl(CompilerDeclContext parent_ctx,
                                        llvm::StringRef name) override;

  void Dump(Stream &stream, llvm::StringRef filter, bool show_color) override;

  // Tsuki-specific
  tsuki::QualType GetBasicType(lldb::BasicType type);
  tsuki::QualType GetOrCreateTsukiType(PdbTypeSymId type);
  tsuki::DeclContext *GetOrCreateTsukiDeclContextForUid(PdbSymUid uid);

  CompilerDecl ToCompilerDecl(tsuki::Decl *decl);
  CompilerType ToCompilerType(tsuki::QualType qt);
  CompilerDeclContext ToCompilerDeclContext(tsuki::DeclContext *context);
  tsuki::QualType FromCompilerType(CompilerType ct);
  tsuki::Decl *FromCompilerDecl(CompilerDecl decl);
  tsuki::DeclContext *FromCompilerDeclContext(CompilerDeclContext context);

  bool CompleteTagDecl(tsuki::TagDecl &tag);

  TypeSystemTsuki &tsuki() { return m_tsuki; }
  TsukiASTImporter &GetTsukiASTImporter() { return m_importer; }

private:
  CompilerDeclContext GetTranslationUnitDecl();
  tsuki::DeclContext *GetParentTsukiDeclContext(PdbSymUid uid);

  tsuki::Decl *TryGetDecl(PdbSymUid uid) const;

  tsuki::FunctionDecl *GetOrCreateFunctionDecl(PdbCompilandSymId func_id);
  tsuki::FunctionDecl *
  GetOrCreateInlinedFunctionDecl(PdbCompilandSymId inlinesite_id);
  tsuki::BlockDecl *GetOrCreateBlockDecl(PdbCompilandSymId block_id);
  tsuki::VarDecl *GetOrCreateVariableDecl(PdbCompilandSymId scope_id,
                                          PdbCompilandSymId var_id);
  tsuki::VarDecl *GetOrCreateVariableDecl(PdbGlobalSymId var_id);

  using TypeIndex = llvm::codeview::TypeIndex;

  tsuki::QualType
  CreatePointerType(const llvm::codeview::PointerRecord &pointer);
  tsuki::QualType
  CreateModifierType(const llvm::codeview::ModifierRecord &modifier);
  tsuki::QualType CreateArrayType(const llvm::codeview::ArrayRecord &array);
  tsuki::QualType CreateRecordType(PdbTypeSymId id,
                                   const llvm::codeview::TagRecord &record);
  tsuki::QualType CreateEnumType(PdbTypeSymId id,
                                 const llvm::codeview::EnumRecord &record);
  tsuki::QualType
  CreateFunctionType(TypeIndex args_type_idx, TypeIndex return_type_idx,
                     llvm::codeview::CallingConvention calling_convention,
                     unsigned int type_quals);
  tsuki::QualType CreateType(PdbTypeSymId type);

  void CreateFunctionParameters(PdbCompilandSymId func_id,
                                tsuki::FunctionDecl &function_decl,
                                uint32_t param_count);
  tsuki::Decl *GetOrCreateSymbolForId(PdbCompilandSymId id);
  tsuki::VarDecl *CreateVariableDecl(PdbSymUid uid,
                                     llvm::codeview::CVSymbol sym,
                                     tsuki::DeclContext &scope);
  tsuki::NamespaceDecl *GetOrCreateNamespaceDecl(const char *name,
                                                 tsuki::DeclContext &context);
  tsuki::FunctionDecl *CreateFunctionDeclFromId(PdbTypeSymId func_tid,
                                                PdbCompilandSymId func_sid);
  tsuki::FunctionDecl *
  CreateFunctionDecl(PdbCompilandSymId func_id, llvm::StringRef func_name,
                     TypeIndex func_ti, CompilerType func_ct,
                     uint32_t param_count, tsuki::StorageClass func_storage,
                     bool is_inline, tsuki::DeclContext *parent);
  void ParseNamespace(tsuki::DeclContext &parent);
  void ParseAllTypes();
  void ParseAllFunctionsAndNonLocalVars();
  void ParseDeclsForSimpleContext(tsuki::DeclContext &context);
  void ParseBlockChildren(PdbCompilandSymId block_id);

  std::pair<tsuki::DeclContext *, std::string>
  CreateDeclInfoForType(const llvm::codeview::TagRecord &record, TypeIndex ti);
  std::pair<tsuki::DeclContext *, std::string>
  CreateDeclInfoForUndecoratedName(llvm::StringRef uname);

  tsuki::DeclContext *
  GetOrCreateDeclContextForCompilandSymbol(PdbCompilandSymId uid);

  tsuki::QualType CreateSimpleType(TypeIndex ti);

  TypeSystemTsuki &m_tsuki;

  TsukiASTImporter m_importer;
  llvm::once_flag m_parse_functions_and_non_local_vars;
  llvm::once_flag m_parse_all_types;
  llvm::DenseMap<tsuki::Decl *, DeclStatus> m_decl_to_status;
  llvm::DenseMap<lldb::user_id_t, tsuki::Decl *> m_uid_to_decl;
  llvm::DenseMap<lldb::user_id_t, tsuki::QualType> m_uid_to_type;

  // From class/struct's opaque_compiler_type_t to a set containing the pairs of
  // method's name and CompilerType.
  llvm::DenseMap<lldb::opaque_compiler_type_t,
                 llvm::SmallSet<std::pair<llvm::StringRef, CompilerType>, 8>>
      m_cxx_record_map;

  using NamespaceSet = llvm::DenseSet<tsuki::NamespaceDecl *>;

  // These namespaces are fully parsed
  NamespaceSet m_parsed_namespaces;

  // We know about these namespaces, but they might not be completely parsed yet
  NamespaceSet m_known_namespaces;
  llvm::DenseMap<tsuki::DeclContext *, NamespaceSet> m_parent_to_namespaces;
};

} // namespace npdb
} // namespace lldb_private

#endif // LLDB_SOURCE_PLUGINS_SYMBOLFILE_NATIVEPDB_PDBASTBUILDERTSUKI_H
