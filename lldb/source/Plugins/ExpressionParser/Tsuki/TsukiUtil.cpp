//===-- TsukiUtil.cpp -----------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// A collection of helper methods and data structures for manipulating tsuki
// types and decls.
//===----------------------------------------------------------------------===//

#include "Plugins/ExpressionParser/Tsuki/TsukiUtil.h"
#include "Plugins/TypeSystem/Tsuki/TypeSystemTsuki.h"

using namespace tsuki;
using namespace lldb_private;

bool TsukiUtil::IsTsukiType(const CompilerType &ct) {
  // Invalid types are never Tsuki types.
  if (!ct)
    return false;

  if (!ct.GetTypeSystem<TypeSystemTsuki>())
    return false;

  if (!ct.GetOpaqueQualType())
    return false;

  return true;
}

tsuki::Decl *TsukiUtil::GetDecl(const CompilerDecl &decl) {
  assert(llvm::isa<TypeSystemTsuki>(decl.GetTypeSystem()));
  return static_cast<tsuki::Decl *>(decl.GetOpaqueDecl());
}

QualType TsukiUtil::GetQualType(const CompilerType &ct) {
  // Make sure we have a tsuki type before making a tsuki::QualType
  if (!IsTsukiType(ct))
    return QualType();

  return QualType::getFromOpaquePtr(ct.GetOpaqueQualType());
}

QualType TsukiUtil::GetCanonicalQualType(const CompilerType &ct) {
  if (!IsTsukiType(ct))
    return QualType();

  return GetQualType(ct).getCanonicalType();
}

CompilerType TsukiUtil::RemoveFastQualifiers(const CompilerType &ct) {
  if (!IsTsukiType(ct))
    return ct;

  QualType qual_type(GetQualType(ct));
  qual_type.removeLocalFastQualifiers();
  return CompilerType(ct.GetTypeSystem(), qual_type.getAsOpaquePtr());
}

tsuki::TagDecl *TsukiUtil::GetAsTagDecl(const CompilerType &type) {
  tsuki::QualType qual_type = TsukiUtil::GetCanonicalQualType(type);
  if (qual_type.isNull())
    return nullptr;

  return qual_type->getAsTagDecl();
}

std::string TsukiUtil::DumpDecl(const tsuki::Decl *d) {
  if (!d)
    return "nullptr";

  std::string result;
  llvm::raw_string_ostream stream(result);
  bool deserialize = false;
  d->dump(stream, deserialize);

  return result;
}

std::string TsukiUtil::ToString(const tsuki::Type *t) {
  return tsuki::QualType(t, 0).getAsString();
}

std::string TsukiUtil::ToString(const CompilerType &c) {
  return TsukiUtil::GetQualType(c).getAsString();
}
