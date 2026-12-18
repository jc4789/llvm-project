//===-- TsukiUtil.h ---------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// A collection of helper methods and data structures for manipulating tsuki
// types and decls.
//===----------------------------------------------------------------------===//

#ifndef LLDB_SOURCE_PLUGINS_EXPRESSIONPARSER_TSUKI_TSUKIUTIL_H
#define LLDB_SOURCE_PLUGINS_EXPRESSIONPARSER_TSUKI_TSUKIUTIL_H

#include "tsuki/AST/DeclBase.h"
#include "tsuki/AST/Type.h"

#include "lldb/Symbol/CompilerType.h"

namespace tsuki {
class TagDecl;
}

namespace lldb_private {
struct TsukiUtil {
  static bool IsTsukiType(const CompilerType &ct);

  /// Returns the tsuki::Decl of the given CompilerDecl.
  /// CompilerDecl has to be valid and represent a tsuki::Decl.
  static tsuki::Decl *GetDecl(const CompilerDecl &decl);

  static tsuki::QualType GetQualType(const CompilerType &ct);

  static tsuki::QualType GetCanonicalQualType(const CompilerType &ct);

  static CompilerType RemoveFastQualifiers(const CompilerType &ct);

  static tsuki::TagDecl *GetAsTagDecl(const CompilerType &type);

  /// Returns a textual representation of the given Decl's AST. Does not
  /// deserialize any child nodes.
  static std::string DumpDecl(const tsuki::Decl *d);
  /// Returns a textual representation of the given type.
  static std::string ToString(const tsuki::Type *t);
  /// Returns a textual representation of the given CompilerType (assuming
  /// its underlying type is a Tsuki type).
  static std::string ToString(const CompilerType &c);
};
}

#endif
