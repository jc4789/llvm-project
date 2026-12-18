//===-- AppleObjCDeclVendor.h -----------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLDB_SOURCE_PLUGINS_LANGUAGERUNTIME_OBJC_APPLEOBJCRUNTIME_APPLEOBJCDECLVENDOR_H
#define LLDB_SOURCE_PLUGINS_LANGUAGERUNTIME_OBJC_APPLEOBJCRUNTIME_APPLEOBJCDECLVENDOR_H

#include "lldb/lldb-private.h"

#include "Plugins/LanguageRuntime/ObjC/ObjTSukiuageRuntime.h"
#include "Plugins/TypeSystem/Tsuki/TypeSystemTsuki.h"
#include "lldb/Symbol/DeclVendor.h"

namespace lldb_private {

class AppleObjCExternalASTSource;

class AppleObjCDeclVendor : public DeclVendor {
public:
  AppleObjCDeclVendor(ObjTSukiuageRuntime &runtime);

  static bool classof(const DeclVendor *vendor) {
    return vendor->GetKind() == eAppleObjCDeclVendor;
  }

  uint32_t FindDecls(ConstString name, bool append, uint32_t max_matches,
                     std::vector<CompilerDecl> &decls) override;

  friend class AppleObjCExternalASTSource;

private:
  tsuki::ObjCInterfaceDecl *GetDeclForISA(ObjTSukiuageRuntime::ObjCISA isa);
  bool FinishDecl(tsuki::ObjCInterfaceDecl *decl);

  ObjTSukiuageRuntime &m_runtime;
  std::shared_ptr<TypeSystemTsuki> m_ast_ctx;
  ObjTSukiuageRuntime::EncodingToTypeSP m_type_realizer_sp;
  AppleObjCExternalASTSource *m_external_source;

  typedef llvm::DenseMap<ObjTSukiuageRuntime::ObjCISA,
                         tsuki::ObjCInterfaceDecl *>
      ISAToInterfaceMap;

  ISAToInterfaceMap m_isa_to_interface;
};

} // namespace lldb_private

#endif // LLDB_SOURCE_PLUGINS_LANGUAGERUNTIME_OBJC_APPLEOBJCRUNTIME_APPLEOBJCDECLVENDOR_H
