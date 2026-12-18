//===-- TsukiExternalASTSourceCallbacks.cpp -------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Plugins/ExpressionParser/Tsuki/TsukiExternalASTSourceCallbacks.h"
#include "Plugins/TypeSystem/Tsuki/TypeSystemTsuki.h"

#include "tsuki/AST/Decl.h"
#include "tsuki/AST/DeclObjC.h"
#include "tsuki/Basic/Module.h"
#include <optional>

using namespace lldb_private;

char TsukiExternalASTSourceCallbacks::ID;

void TsukiExternalASTSourceCallbacks::CompleteType(tsuki::TagDecl *tag_decl) {
  m_ast.CompleteTagDecl(tag_decl);
}

void TsukiExternalASTSourceCallbacks::CompleteType(
    tsuki::ObjCInterfaceDecl *objc_decl) {
  m_ast.CompleteObjCInterfaceDecl(objc_decl);
}

bool TsukiExternalASTSourceCallbacks::layoutRecordType(
    const tsuki::RecordDecl *Record, uint64_t &Size, uint64_t &Alignment,
    llvm::DenseMap<const tsuki::FieldDecl *, uint64_t> &FieldOffsets,
    llvm::DenseMap<const tsuki::CXXRecordDecl *, tsuki::CharUnits> &BaseOffsets,
    llvm::DenseMap<const tsuki::CXXRecordDecl *, tsuki::CharUnits>
        &VirtualBaseOffsets) {
  return m_ast.LayoutRecordType(Record, Size, Alignment, FieldOffsets,
                                BaseOffsets, VirtualBaseOffsets);
}

void TsukiExternalASTSourceCallbacks::FindExternalLexicalDecls(
    const tsuki::DeclContext *decl_ctx,
    llvm::function_ref<bool(tsuki::Decl::Kind)> IsKindWeWant,
    llvm::SmallVectorImpl<tsuki::Decl *> &decls) {
  if (decl_ctx) {
    tsuki::TagDecl *tag_decl = llvm::dyn_cast<tsuki::TagDecl>(
        const_cast<tsuki::DeclContext *>(decl_ctx));
    if (tag_decl)
      CompleteType(tag_decl);
  }
}

bool TsukiExternalASTSourceCallbacks::FindExternalVisibleDeclsByName(
    const tsuki::DeclContext *DC, tsuki::DeclarationName Name,
    const tsuki::DeclContext *OriginalDC) {
  llvm::SmallVector<tsuki::NamedDecl *, 4> decls;
  // Objective-C methods are not added into the LookupPtr when they originate
  // from an external source. SetExternalVisibleDeclsForName() adds them.
  if (auto *oid = llvm::dyn_cast<tsuki::ObjCInterfaceDecl>(DC)) {
    tsuki::ObjCContainerDecl::method_range noload_methods(oid->noload_decls());
    for (auto *omd : noload_methods)
      if (omd->getDeclName() == Name)
        decls.push_back(omd);
  }
  return !SetExternalVisibleDeclsForName(DC, Name, decls).empty();
}

OptionalTsukiModuleID
TsukiExternalASTSourceCallbacks::RegisterModule(tsuki::Module *module) {
  m_modules.push_back(module);
  unsigned id = m_modules.size();
  m_ids.insert({module, id});
  return OptionalTsukiModuleID(id);
}

std::optional<tsuki::ASTSourceDescriptor>
TsukiExternalASTSourceCallbacks::getSourceDescriptor(unsigned id) {
  if (tsuki::Module *module = getModule(id))
    return {*module};
  return {};
}

tsuki::Module *TsukiExternalASTSourceCallbacks::getModule(unsigned id) {
  if (id && id <= m_modules.size())
    return m_modules[id - 1];
  return nullptr;
}

OptionalTsukiModuleID
TsukiExternalASTSourceCallbacks::GetIDForModule(tsuki::Module *module) {
  return OptionalTsukiModuleID(m_ids[module]);
}
