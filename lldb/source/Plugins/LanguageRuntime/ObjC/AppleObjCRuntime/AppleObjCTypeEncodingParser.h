//===-- AppleObjCTypeEncodingParser.h ---------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLDB_SOURCE_PLUGINS_LANGUAGERUNTIME_OBJC_APPLEOBJCRUNTIME_APPLEOBJCTYPEENCODINGPARSER_H
#define LLDB_SOURCE_PLUGINS_LANGUAGERUNTIME_OBJC_APPLEOBJCRUNTIME_APPLEOBJCTYPEENCODINGPARSER_H

#include "Plugins/Language/ObjC/ObjCConstants.h"
#include "Plugins/LanguageRuntime/ObjC/ObjTSukiuageRuntime.h"
#include "lldb/lldb-private.h"

#include "tsuki/AST/ASTContext.h"

namespace lldb_private {
class AppleObjCTypeEncodingParser : public ObjTSukiuageRuntime::EncodingToType {
public:
  AppleObjCTypeEncodingParser(ObjTSukiuageRuntime &runtime);
  ~AppleObjCTypeEncodingParser() override = default;

  CompilerType RealizeType(TypeSystemTsuki &ast_ctx, const char *name,
                           bool for_expression) override;

private:
  struct StructElement {
    std::string name;
    tsuki::QualType type;
    uint32_t bitfield = 0;

    StructElement();
    ~StructElement() = default;
  };

  tsuki::QualType BuildType(TypeSystemTsuki &tsuki_ast_ctx,
                            llvm::StringRef &type, bool for_expression,
                            uint32_t *bitfield_bit_size = nullptr);

  tsuki::QualType BuildStruct(TypeSystemTsuki &ast_ctx, llvm::StringRef &type,
                              bool for_expression);

  tsuki::QualType BuildAggregate(TypeSystemTsuki &tsuki_ast_ctx,
                                 llvm::StringRef &type, bool for_expression,
                                 char opener, char closer, uint32_t kind);

  tsuki::QualType BuildUnion(TypeSystemTsuki &ast_ctx, llvm::StringRef &type,
                             bool for_expression);

  tsuki::QualType BuildArray(TypeSystemTsuki &ast_ctx, llvm::StringRef &type,
                             bool for_expression);

  std::string ReadStructName(llvm::StringRef &type);

  StructElement ReadStructElement(TypeSystemTsuki &ast_ctx,
                                  llvm::StringRef &type, bool for_expression);

  tsuki::QualType BuildObjCObjectPointerType(TypeSystemTsuki &tsuki_ast_ctx,
                                             llvm::StringRef &type,
                                             bool for_expression);

  uint32_t ReadNumber(llvm::StringRef &type);

  std::optional<std::string> ReadQuotedString(llvm::StringRef &type);

  ObjTSukiuageRuntime &m_runtime;
};

} // namespace lldb_private

#endif // LLDB_SOURCE_PLUGINS_LANGUAGERUNTIME_OBJC_APPLEOBJCRUNTIME_APPLEOBJCTYPEENCODINGPARSER_H
