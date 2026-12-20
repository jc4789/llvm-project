//===--- ImplementationNames.cpp - 実装だけが書く名前 ---------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/Basic/ImplementationNames.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/Twine.h"

using namespace llvm;

namespace clang::nocturne {

namespace {
struct Entry {
  StringRef Name, Write, Header, WriteCXX, HeaderCXX;
  bool Same;
};
struct PrefixEntry {
  StringRef Prefix, Write, Header, WriteCXX, HeaderCXX;
};
struct AttributeEntry {
  StringRef Name, Write;
  bool QuoteFirst;
  StringRef Form;
};

constexpr StringRef StandardNames[] = {
#define STANDARD(Name) #Name,
#include "clang/Basic/ImplementationNames.def"
};
constexpr StringRef ParsedNames[] = {
#define PARSED(Name) #Name,
#include "clang/Basic/ImplementationNames.def"
};
constexpr Entry Entries[] = {
#define RESERVED(Name, Write, Header, WriteCXX, HeaderCXX, Same)               \
  {#Name, Write, Header, WriteCXX, HeaderCXX, Same},
#include "clang/Basic/ImplementationNames.def"
};
constexpr PrefixEntry PrefixEntries[] = {
#define RESERVED_PREFIX(Prefix, Write, Header, WriteCXX, HeaderCXX)            \
  {#Prefix, Write, Header, WriteCXX, HeaderCXX},
#include "clang/Basic/ImplementationNames.def"
};
constexpr AttributeEntry AttributeEntries[] = {
#define GNU_ATTRIBUTE(Name, Write, QuoteFirst) {#Name, Write, QuoteFirst, ""},
#define GNU_ATTRIBUTE_FORM(Name, Text) {#Name, "", false, Text},
#include "clang/Basic/ImplementationNames.def"
};
constexpr StringRef OtherPlatformNames[] = {
#define OTHER_PLATFORM(Name) #Name,
#include "clang/Basic/ImplementationNames.def"
};

bool contains(ArrayRef<StringRef> Names, StringRef Name) {
  return llvm::is_contained(Names, Name);
}
} // namespace

bool isReservedSpelling(StringRef Name) {
  return Name.size() >= 2 && Name[0] == '_' &&
         (Name[1] == '_' || (Name[1] >= 'A' && Name[1] <= 'Z'));
}

bool isStandardReservedName(StringRef Name) {
  return contains(StandardNames, Name);
}

bool isParsedImplementationName(StringRef Name) {
  return contains(ParsedNames, Name);
}

std::optional<ProgramSpelling> programSpelling(StringRef Name) {
  for (const Entry &E : Entries)
    if (E.Name == Name)
      return ProgramSpelling{E.Write.str(), E.Header, E.WriteCXX.str(),
                             E.HeaderCXX, E.Same};
  // 一番長い接頭辞。
  const PrefixEntry *Best = nullptr;
  for (const PrefixEntry &P : PrefixEntries)
    if (Name.starts_with(P.Prefix) &&
        (!Best || P.Prefix.size() > Best->Prefix.size()))
      Best = &P;
  if (!Best)
    return std::nullopt;
  StringRef Rest = Name.drop_front(Best->Prefix.size());
  auto Replace = [&](StringRef Write) {
    return Write.empty() ? std::string() : (Twine(Write) + Rest).str();
  };
  return ProgramSpelling{Replace(Best->Write), Best->Header,
                         Replace(Best->WriteCXX), Best->HeaderCXX,
                         !Best->Write.empty()};
}

void forEachTableName(function_ref<void(StringRef)> Fn) {
  for (const Entry &E : Entries)
    Fn(E.Name);
}

std::optional<AttributeSpelling> gnuAttributeSpelling(StringRef Name) {
  for (const AttributeEntry &E : AttributeEntries)
    if (E.Name == Name)
      return AttributeSpelling{E.Write, E.QuoteFirst, E.Form};
  return std::nullopt;
}

bool isOtherPlatformName(StringRef Name) {
  return contains(OtherPlatformNames, Name);
}

} // namespace clang::nocturne
