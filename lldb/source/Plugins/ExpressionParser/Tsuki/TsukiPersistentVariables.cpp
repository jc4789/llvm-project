//===-- TsukiPersistentVariables.cpp --------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "TsukiPersistentVariables.h"
#include "TsukiASTImporter.h"
#include "TsukiModulesDeclVendor.h"

#include "Plugins/TypeSystem/Tsuki/TypeSystemTsuki.h"
#include "lldb/Core/Value.h"
#include "lldb/Target/Target.h"
#include "lldb/Utility/DataExtractor.h"
#include "lldb/Utility/Log.h"
#include "lldb/Utility/StreamString.h"

#include "tsuki/AST/Decl.h"

#include "llvm/ADT/StringMap.h"
#include <optional>
#include <memory>

using namespace lldb;
using namespace lldb_private;

char TsukiPersistentVariables::ID;

TsukiPersistentVariables::TsukiPersistentVariables(
    std::shared_ptr<Target> target_sp)
    : m_target_sp(target_sp) {}

ExpressionVariableSP TsukiPersistentVariables::CreatePersistentVariable(
    const lldb::ValueObjectSP &valobj_sp) {
  return AddNewlyConstructedVariable(new TsukiExpressionVariable(valobj_sp));
}

ExpressionVariableSP TsukiPersistentVariables::CreatePersistentVariable(
    ExecutionContextScope *exe_scope, ConstString name,
    const CompilerType &compiler_type, lldb::ByteOrder byte_order,
    uint32_t addr_byte_size) {
  return AddNewlyConstructedVariable(new TsukiExpressionVariable(
      exe_scope, name, compiler_type, byte_order, addr_byte_size));
}

void TsukiPersistentVariables::RemovePersistentVariable(
    lldb::ExpressionVariableSP variable) {
  RemoveVariable(variable);

  // Check if the removed variable was the last one that was created. If yes,
  // reuse the variable id for the next variable.

  // Nothing to do if we have not assigned a variable id so far.
  if (m_next_persistent_variable_id == 0)
    return;

  llvm::StringRef name = variable->GetName().GetStringRef();
  // Remove the prefix from the variable that only the indes is left.
  if (!name.consume_front(GetPersistentVariablePrefix(false)))
    return;

  // Check if the variable contained a variable id.
  uint32_t variable_id;
  if (name.getAsInteger(10, variable_id))
    return;
  // If it's the most recent variable id that was assigned, make sure that this
  // variable id will be used for the next persistent variable.
  if (variable_id == m_next_persistent_variable_id - 1)
    m_next_persistent_variable_id--;
}

std::optional<CompilerType>
TsukiPersistentVariables::GetCompilerTypeFromPersistentDecl(
    ConstString type_name) {
  PersistentDecl p = m_persistent_decls.lookup(type_name.GetCString());

  if (p.m_decl == nullptr)
    return std::nullopt;

  auto ctx = std::static_pointer_cast<TypeSystemTsuki>(p.m_context.lock());
  if (tsuki::TypeDecl *tdecl = llvm::dyn_cast<tsuki::TypeDecl>(p.m_decl)) {
    opaque_compiler_type_t t =
        static_cast<opaque_compiler_type_t>(const_cast<tsuki::Type *>(
            ctx->getASTContext().getTypeDeclType(tdecl).getTypePtr()));
    return CompilerType(p.m_context, t);
  }
  return std::nullopt;
}

void TsukiPersistentVariables::RegisterPersistentDecl(
    ConstString name, tsuki::NamedDecl *decl,
    std::shared_ptr<TypeSystemTsuki> ctx) {
  PersistentDecl p = {decl, ctx};
  m_persistent_decls.insert(std::make_pair(name.GetCString(), p));

  if (tsuki::EnumDecl *enum_decl = llvm::dyn_cast<tsuki::EnumDecl>(decl)) {
    for (tsuki::EnumConstantDecl *enumerator_decl : enum_decl->enumerators()) {
      p = {enumerator_decl, ctx};
      m_persistent_decls.insert(std::make_pair(
          ConstString(enumerator_decl->getNameAsString()).GetCString(), p));
    }
  }
}

tsuki::NamedDecl *
TsukiPersistentVariables::GetPersistentDecl(ConstString name) {
  return m_persistent_decls.lookup(name.GetCString()).m_decl;
}

std::shared_ptr<TsukiASTImporter>
TsukiPersistentVariables::GetTsukiASTImporter() {
  if (!m_ast_importer_sp) {
    m_ast_importer_sp = std::make_shared<TsukiASTImporter>();
  }
  return m_ast_importer_sp;
}

std::shared_ptr<TsukiModulesDeclVendor>
TsukiPersistentVariables::GetTsukiModulesDeclVendor() {
  if (!m_modules_decl_vendor_sp) {
    m_modules_decl_vendor_sp.reset(
        TsukiModulesDeclVendor::Create(*m_target_sp));
  }
  return m_modules_decl_vendor_sp;
}

ConstString
TsukiPersistentVariables::GetNextPersistentVariableName(bool is_error) {
  llvm::SmallString<64> name;
  {
    llvm::raw_svector_ostream os(name);
    os << GetPersistentVariablePrefix(is_error)
       << m_next_persistent_variable_id++;
  }
  return ConstString(name);
}
