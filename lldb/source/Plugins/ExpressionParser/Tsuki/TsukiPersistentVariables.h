//===-- TsukiPersistentVariables.h ------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLDB_SOURCE_PLUGINS_EXPRESSIONPARSER_TSUKI_TSUKIPERSISTENTVARIABLES_H
#define LLDB_SOURCE_PLUGINS_EXPRESSIONPARSER_TSUKI_TSUKIPERSISTENTVARIABLES_H

#include "llvm/ADT/DenseMap.h"

#include "TsukiExpressionVariable.h"
#include "TsukiModulesDeclVendor.h"

#include "lldb/Expression/ExpressionVariable.h"
#include <optional>

namespace lldb_private {

class TsukiASTImporter;
class TsukiModulesDeclVendor;
class Target;
class TypeSystemTsuki;

/// \class TsukiPersistentVariables TsukiPersistentVariables.h
/// "lldb/Expression/TsukiPersistentVariables.h" Manages persistent values
/// that need to be preserved between expression invocations.
///
/// A list of variables that can be accessed and updated by any expression.  See
/// TsukiPersistentVariable for more discussion.  Also provides an increasing,
/// 0-based counter for naming result variables.
class TsukiPersistentVariables
    : public llvm::RTTIExtends<TsukiPersistentVariables,
                               PersistentExpressionState> {
public:
  // LLVM RTTI support
  static char ID;

  TsukiPersistentVariables(std::shared_ptr<Target> target_sp);

  ~TsukiPersistentVariables() override = default;

  std::shared_ptr<TsukiASTImporter> GetTsukiASTImporter();
  std::shared_ptr<TsukiModulesDeclVendor> GetTsukiModulesDeclVendor();

  lldb::ExpressionVariableSP
  CreatePersistentVariable(const lldb::ValueObjectSP &valobj_sp) override;

  lldb::ExpressionVariableSP CreatePersistentVariable(
      ExecutionContextScope *exe_scope, ConstString name,
      const CompilerType &compiler_type, lldb::ByteOrder byte_order,
      uint32_t addr_byte_size) override;

  void RemovePersistentVariable(lldb::ExpressionVariableSP variable) override;

  ConstString GetNextPersistentVariableName(bool is_error = false) override;

  /// Returns the next file name that should be used for user expressions.
  std::string GetNextExprFileName() {
    std::string name;
    name.append("<user expression ");
    name.append(std::to_string(m_next_user_file_id++));
    name.append(">");
    return name;
  }

  std::optional<CompilerType>
  GetCompilerTypeFromPersistentDecl(ConstString type_name) override;

  void RegisterPersistentDecl(ConstString name, tsuki::NamedDecl *decl,
                              std::shared_ptr<TypeSystemTsuki> ctx);

  tsuki::NamedDecl *GetPersistentDecl(ConstString name);

  void AddHandLoadedTsukiModule(TsukiModulesDeclVendor::ModuleID module) {
    m_hand_loaded_tsuki_modules.push_back(module);
  }

  const TsukiModulesDeclVendor::ModuleVector &GetHandLoadedTsukiModules() {
    return m_hand_loaded_tsuki_modules;
  }

protected:
  llvm::StringRef
  GetPersistentVariablePrefix(bool is_error = false) const override {
    return "$";
  }

private:
  /// The counter used by GetNextExprFileName.
  uint32_t m_next_user_file_id = 0;
  // The counter used by GetNextPersistentVariableName
  uint32_t m_next_persistent_variable_id = 0;

  struct PersistentDecl {
    /// The persistent decl.
    tsuki::NamedDecl *m_decl = nullptr;
    /// The TypeSystemTsuki for the ASTContext of m_decl.
    lldb::TypeSystemWP m_context;
  };

  typedef llvm::DenseMap<const char *, PersistentDecl> PersistentDeclMap;
  PersistentDeclMap
      m_persistent_decls; ///< Persistent entities declared by the user.

  TsukiModulesDeclVendor::ModuleVector
      m_hand_loaded_tsuki_modules; ///< These are Tsuki modules we hand-loaded;
                                   ///these are the highest-
                                   ///< priority source for macros.
  std::shared_ptr<TsukiASTImporter> m_ast_importer_sp;
  std::shared_ptr<TsukiModulesDeclVendor> m_modules_decl_vendor_sp;
  std::shared_ptr<Target> m_target_sp;
};

} // namespace lldb_private

#endif // LLDB_SOURCE_PLUGINS_EXPRESSIONPARSER_TSUKI_TSUKIPERSISTENTVARIABLES_H
