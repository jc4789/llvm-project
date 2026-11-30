//===- NOSObjectFile.cpp - .NOS object slice ------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// オブジェクトのスライス（nos.h の struct nos_object と SECTIONS、SYMBOLS、
// RELOCATIONS、GROUPS、STRINGS）。セクション、シンボル、リロケーションの
// DataRefImpl の d.a は、それぞれのテーブルの番号。
//
//===----------------------------------------------------------------------===//

#include "NOSRead.h"
#include "llvm/MC/MCSectionNOS.h"
#include "llvm/Object/Error.h"
#include "llvm/Object/NOS.h"
#include <cstddef>

using namespace llvm;
using namespace llvm::object;
using namespace llvm::object::nos;

static const TableRule ObjectRules[] = {
    {},
    /* NOS_OBJECT_STRINGS */ {0, false, false, false},
    /* NOS_OBJECT_SECTIONS */ {NOS_MIN_SECTION, true, false, false},
    /* NOS_OBJECT_SYMBOLS */ {NOS_MIN_SYMBOL, true, false, false},
    /* NOS_OBJECT_RELOCATIONS */ {NOS_MIN_RELOCATION, true, false, false},
    /* NOS_OBJECT_GROUPS */ {NOS_MIN_GROUP, true, false, false},
    /* NOS_OBJECT_CONTRACT_SYMBOLS */ {NOS_MIN_CONTRACT_SYMBOL, false, false, false},
};
static_assert(std::size(ObjectRules) == NOS_OBJECT_CONTRACT_SYMBOLS + 1,
              "オブジェクトのテーブルの決まり");

static bool isEmptyRole(uint32_t Role) {
  return Role == NOS_ROLE_ZERO || Role == NOS_ROLE_TLS_ZERO;
}

Expected<std::unique_ptr<NOSObjectFile>>
NOSObjectFile::create(MemoryBufferRef Buffer) {
  Expected<NOSFile> File = NOSFile::create(Buffer);
  if (!File)
    return File.takeError();
  if (File->kind() != NOS_KIND_OBJECT)
    return createError("オブジェクトのファイルではない");
  Expected<ArrayRef<uint8_t>> Slice = File->sliceBytes(0);
  if (!Slice)
    return Slice.takeError();
  std::unique_ptr<NOSObjectFile> O(new NOSObjectFile(Buffer, *Slice));
  if (Error E = O->readTables(File->slice(0).head))
    return std::move(E);
  if (Error E = O->checkSections())
    return std::move(E);
  if (Error E = O->checkSymbols())
    return std::move(E);
  if (Error E = O->checkGroups())
    return std::move(E);
  if (Error E = O->checkContracts())
    return std::move(E);
  return std::move(O);
}

Error NOSObjectFile::readTables(uint64_t Head) {
  Expected<nos_object> H = readSliceHead<nos_object>(Slice, Head, NOS_MIN_OBJECT);
  if (!H)
    return H.takeError();
  if (Error E = checkTableArray(H->table_count, H->table_bytes, H->tables,
                                Slice.size()))
    return E;
  if (Error E = checkFeatures(Slice, H->features, H->feature_count))
    return E;
  NOSTable Tables[std::size(ObjectRules)];
  if (Error E = readTableList(Slice, H->tables, H->table_count, H->table_bytes,
                              ObjectRules, Tables, {}))
    return E;
  if ((Tables[NOS_OBJECT_SECTIONS].Present ||
       Tables[NOS_OBJECT_SYMBOLS].Present) &&
      !Tables[NOS_OBJECT_STRINGS].Present)
    return createError("STRINGS がない");
  Strings = tableBytes(Slice, Tables[NOS_OBJECT_STRINGS]);
  Sections = Tables[NOS_OBJECT_SECTIONS];
  Symbols = Tables[NOS_OBJECT_SYMBOLS];
  Relocations = Tables[NOS_OBJECT_RELOCATIONS];
  Groups = Tables[NOS_OBJECT_GROUPS];
  Contracts = Tables[NOS_OBJECT_CONTRACT_SYMBOLS];
  if (Contracts.Present && !Tables[NOS_OBJECT_STRINGS].Present)
    return createError("STRINGS がない");
  return Error::success();
}

Error NOSObjectFile::checkSections() const {
  for (uint32_t I = 0; I < Sections.count(); I++) {
    nos_section C = getNOSSection(I);
    auto Bad = [&](const char *Why) {
      return createError("セクション " + Twine(I) + "：" + Why);
    };
    if (!isString(Strings, C.name))
      return Bad("名前");
    if (C.role < NOS_ROLE_CODE || C.role > NOS_ROLE_STACK_SIZES || C.align_shift > 30)
      return Bad("役割かアラインメント");
    if (C.flags & 0xFFFFu &
        ~(NOS_SECTION_RETAIN | NOS_SECTION_MERGE | NOS_SECTION_STRINGS))
      return Bad("旗");
    bool Merge = C.flags & NOS_SECTION_MERGE;
    if (((C.flags & NOS_SECTION_STRINGS) && !Merge) ||
        (Merge && (!C.entry_bytes || C.bytes % C.entry_bytes)))
      return Bad("まとめてよいセクションの要素");
    if (C.group > Groups.count() || C.parent > Sections.count() ||
        C.parent == I + 1)
      return Bad("グループか親");
    if (C.role == NOS_ROLE_DEBUG
            ? C.dwarf_part < NOS_DWARF_INFO || C.dwarf_part > NOS_DWARF_PUBTYPES
            : C.dwarf_part != 0)
      return Bad("DWARF の部分");
    if (isEmptyRole(C.role) ? C.offset != 0
                            : !within(C.offset, C.bytes, Slice.size()))
      return Bad("中身がスライスの外");
    if (!within(C.relocation_first, C.relocation_count, Relocations.count()))
      return Bad("リロケーションの範囲");
    if (C.relocation_count && (isEmptyRole(C.role) ||
                               C.role == NOS_ROLE_DECLARATION ||
                               C.role == NOS_ROLE_BLOB))
      return Bad("リロケーションを持てない役割");
    if (C.role == NOS_ROLE_UNWIND &&
        (!C.parent || C.align_shift != 3 || C.bytes % sizeof(nos_unwind)))
      return Bad("巻き戻しの記録（親が無い、アラインメントが 8 でない、"
                 "大きさが 80 byte の倍数でない）");
    if (C.role == NOS_ROLE_DECLARATION &&
        !NOS::isDeclarationName(stringAt(Strings, C.name)))
      return Bad("宣言のセクションの名前");
    for (uint64_t K = 0; K < C.relocation_count; K++) {
      nos_relocation R = getNOSRelocation(C.relocation_first + K);
      uint32_t Bytes = nosX86_64RelocationBytes(R.kind);
      if (!Bytes || R.symbol >= Symbols.count() ||
          !within(R.offset, Bytes, C.bytes))
        return Bad("リロケーション");
      if (C.role == NOS_ROLE_STACK_SIZES && R.kind != NOS_X86_64_ABS64)
        return Bad("フレームの記録のリロケーションが ABS64 でない");
      if (C.role == NOS_ROLE_UNWIND) {
        // 記録の start と language の欄だけ（common/nos.h）。
        uint64_t Field = R.offset % sizeof(nos_unwind);
        if (R.kind != NOS_X86_64_IMAGE64)
          return Bad("巻き戻しの記録のリロケーションが IMAGE64 でない");
        if (Field != offsetof(nos_unwind, start) &&
            Field != offsetof(nos_unwind, language))
          return Bad("巻き戻しの記録の start と language でない欄のリロケーション");
      }
    }
  }
  return Error::success();
}

Error NOSObjectFile::checkSymbols() const {
  for (uint32_t I = 0; I < Symbols.count(); I++) {
    nos_symbol Y = getNOSSymbol(I);
    auto Bad = [&](const char *Why) {
      return createError("シンボル " + Twine(I) + "：" + Why);
    };
    if (!isString(Strings, Y.name))
      return Bad("名前");
    if (Y.binding < NOS_BINDING_LOCAL || Y.binding > NOS_BINDING_WEAK ||
        Y.type > NOS_SYMBOL_FILE || Y.visibility < NOS_VISIBILITY_IMAGE ||
        Y.visibility > NOS_VISIBILITY_EXPORTABLE || Y.flags)
      return Bad("種類");
    bool Defined =
        Y.section != NOS_SYMBOL_UNDEFINED && Y.section != NOS_SYMBOL_ABSOLUTE;
    if (Defined && Y.section > Sections.count())
      return Bad("セクション");
    if (Y.type == NOS_SYMBOL_FILE && Y.section != NOS_SYMBOL_ABSOLUTE)
      return Bad("ファイルのシンボルが絶対でない");
    if (Defined) {
      nos_section C = getNOSSection(Y.section - 1);
      if (Y.type == NOS_SYMBOL_TLS && C.role != NOS_ROLE_TLS_DATA &&
          C.role != NOS_ROLE_TLS_ZERO)
        return Bad("TLS のシンボルが TLS のセクションの外");
      if (Y.value > C.bytes)
        return Bad("値がセクションの外");
    }
  }
  return Error::success();
}

Error NOSObjectFile::checkGroups() const {
  for (uint32_t I = 0; I < Groups.count(); I++) {
    nos_group G = getNOSGroup(I);
    if (G.symbol >= Symbols.count() || G.rule != NOS_GROUP_FIRST)
      return createError("グループ " + Twine(I));
    if (getNOSSymbol(G.symbol).section == NOS_SYMBOL_UNDEFINED)
      return createError("グループ " + Twine(I) +
                         "：名づけるシンボルが未定義");
  }
  return Error::success();
}

Error NOSObjectFile::checkContracts() const {
  for (uint32_t I = 0; I < Contracts.count(); I++) {
    nos_contract_symbol C = getNOSContractSymbol(I);
    if (C.symbol >= Symbols.count() ||
        (I > 0 && getNOSContractSymbol(I - 1).symbol >= C.symbol))
      return createError("契約の参照 " + Twine(I) + "：シンボルの順");
    if (getNOSSymbol(C.symbol).section != NOS_SYMBOL_UNDEFINED)
      return createError("契約の参照 " + Twine(I) + "：シンボルが未定義でない");
    if (!isString(Strings, C.provider) || stringAt(Strings, C.provider).empty())
      return createError("契約の参照 " + Twine(I) + "：プロバイダーの名前");
  }
  return Error::success();
}

//===----------------------------------------------------------------------===//
// テーブルの中身
//===----------------------------------------------------------------------===//

nos_contract_symbol NOSObjectFile::getNOSContractSymbol(uint32_t Index) const {
  return readKnown<nos_contract_symbol>(
      Slice, Contracts.Offset + uint64_t(Index) * Contracts.EntryBytes,
      Contracts.EntryBytes);
}

nos_section NOSObjectFile::getNOSSection(uint32_t Index) const {
  return readKnown<nos_section>(
      Slice, Sections.Offset + uint64_t(Index) * Sections.EntryBytes,
      Sections.EntryBytes);
}

StringRef NOSObjectFile::getNOSSectionName(uint32_t Index) const {
  return stringAt(Strings, getNOSSection(Index).name);
}

ArrayRef<uint8_t> NOSObjectFile::getNOSSectionContents(uint32_t Index) const {
  nos_section C = getNOSSection(Index);
  if (isEmptyRole(C.role))
    return {};
  return Slice.slice(C.offset, C.bytes);
}

nos_symbol NOSObjectFile::getNOSSymbol(uint32_t Index) const {
  return readKnown<nos_symbol>(
      Slice, Symbols.Offset + uint64_t(Index) * Symbols.EntryBytes,
      Symbols.EntryBytes);
}

StringRef NOSObjectFile::getNOSSymbolName(uint32_t Index) const {
  return stringAt(Strings, getNOSSymbol(Index).name);
}

nos_relocation NOSObjectFile::getNOSRelocation(uint64_t Index) const {
  return readKnown<nos_relocation>(
      Slice, Relocations.Offset + Index * Relocations.EntryBytes,
      Relocations.EntryBytes);
}

nos_group NOSObjectFile::getNOSGroup(uint32_t Index) const {
  return readKnown<nos_group>(
      Slice, Groups.Offset + uint64_t(Index) * Groups.EntryBytes,
      Groups.EntryBytes);
}

uint64_t NOSObjectFile::getSymbolSize(DataRefImpl Symb) const {
  return getNOSSymbol(Symb.d.a).size;
}

int64_t NOSObjectFile::getRelocationAddend(DataRefImpl Rel) const {
  return getNOSRelocation(Rel.d.a).addend;
}

//===----------------------------------------------------------------------===//
// シンボル
//===----------------------------------------------------------------------===//

void NOSObjectFile::moveSymbolNext(DataRefImpl &Symb) const { Symb.d.a++; }

Expected<uint32_t> NOSObjectFile::getSymbolFlags(DataRefImpl Symb) const {
  nos_symbol Y = getNOSSymbol(Symb.d.a);
  uint32_t Flags = SymbolRef::SF_None;
  if (Y.binding != NOS_BINDING_LOCAL)
    Flags |= SymbolRef::SF_Global;
  if (Y.binding == NOS_BINDING_WEAK)
    Flags |= SymbolRef::SF_Weak;
  if (Y.section == NOS_SYMBOL_UNDEFINED)
    Flags |= SymbolRef::SF_Undefined;
  else if (Y.section == NOS_SYMBOL_ABSOLUTE)
    Flags |= SymbolRef::SF_Absolute;
  if (Y.type == NOS_SYMBOL_SECTION || Y.type == NOS_SYMBOL_FILE)
    Flags |= SymbolRef::SF_FormatSpecific;
  // 見え方は、定義された GLOBAL と WEAK のシンボルだけが持つ（nos.h）。
  if (Y.binding != NOS_BINDING_LOCAL && Y.section != NOS_SYMBOL_UNDEFINED)
    Flags |= Y.visibility == NOS_VISIBILITY_EXPORTABLE ? SymbolRef::SF_Exported
                                                       : SymbolRef::SF_Hidden;
  return Flags;
}

basic_symbol_iterator NOSObjectFile::symbol_begin() const {
  DataRefImpl Symb;
  Symb.d.a = 0;
  return basic_symbol_iterator(SymbolRef(Symb, this));
}

basic_symbol_iterator NOSObjectFile::symbol_end() const {
  DataRefImpl Symb;
  Symb.d.a = Symbols.count();
  return basic_symbol_iterator(SymbolRef(Symb, this));
}

Expected<StringRef> NOSObjectFile::getSymbolName(DataRefImpl Symb) const {
  return getNOSSymbolName(Symb.d.a);
}

Expected<uint64_t> NOSObjectFile::getSymbolAddress(DataRefImpl Symb) const {
  return getSymbolValueImpl(Symb); // セクションのアドレスは 0
}

uint64_t NOSObjectFile::getSymbolValueImpl(DataRefImpl Symb) const {
  nos_symbol Y = getNOSSymbol(Symb.d.a);
  return Y.section == NOS_SYMBOL_UNDEFINED ? 0 : Y.value;
}

uint64_t NOSObjectFile::getCommonSymbolSizeImpl(DataRefImpl Symb) const {
  // .NOS に共通シンボルは無く、SF_Common を返さないので呼ばれない。
  llvm_unreachable(".NOS のシンボルは共通シンボルにならない");
}

Expected<SymbolRef::Type> NOSObjectFile::getSymbolType(DataRefImpl Symb) const {
  switch (static_cast<nos_symbol_type>(getNOSSymbol(Symb.d.a).type)) {
  case NOS_SYMBOL_NONE:
    return SymbolRef::ST_Unknown;
  case NOS_SYMBOL_FUNCTION:
    return SymbolRef::ST_Function;
  case NOS_SYMBOL_DATA:
    return SymbolRef::ST_Data;
  case NOS_SYMBOL_TLS:
    return SymbolRef::ST_Other;
  case NOS_SYMBOL_SECTION:
    return SymbolRef::ST_Debug;
  case NOS_SYMBOL_FILE:
    return SymbolRef::ST_File;
  }
  llvm_unreachable("checkSymbols が型を確かめている");
}

Expected<section_iterator>
NOSObjectFile::getSymbolSection(DataRefImpl Symb) const {
  nos_symbol Y = getNOSSymbol(Symb.d.a);
  if (Y.section == NOS_SYMBOL_UNDEFINED || Y.section == NOS_SYMBOL_ABSOLUTE)
    return section_end();
  DataRefImpl Sec;
  Sec.d.a = Y.section - 1;
  return section_iterator(SectionRef(Sec, this));
}

//===----------------------------------------------------------------------===//
// セクション
//===----------------------------------------------------------------------===//

section_iterator NOSObjectFile::section_begin() const {
  DataRefImpl Sec;
  Sec.d.a = 0;
  return section_iterator(SectionRef(Sec, this));
}

section_iterator NOSObjectFile::section_end() const {
  DataRefImpl Sec;
  Sec.d.a = Sections.count();
  return section_iterator(SectionRef(Sec, this));
}

void NOSObjectFile::moveSectionNext(DataRefImpl &Sec) const { Sec.d.a++; }

Expected<StringRef> NOSObjectFile::getSectionName(DataRefImpl Sec) const {
  return getNOSSectionName(Sec.d.a);
}

uint64_t NOSObjectFile::getSectionSize(DataRefImpl Sec) const {
  return getNOSSection(Sec.d.a).bytes;
}

Expected<ArrayRef<uint8_t>>
NOSObjectFile::getSectionContents(DataRefImpl Sec) const {
  return getNOSSectionContents(Sec.d.a);
}

uint64_t NOSObjectFile::getSectionAlignment(DataRefImpl Sec) const {
  return uint64_t(1) << getNOSSection(Sec.d.a).align_shift;
}

bool NOSObjectFile::isSectionText(DataRefImpl Sec) const {
  return getNOSSection(Sec.d.a).role == NOS_ROLE_CODE;
}

bool NOSObjectFile::isSectionData(DataRefImpl Sec) const {
  uint32_t Role = getNOSSection(Sec.d.a).role;
  return NOS::isMappedRole(Role) && Role != NOS_ROLE_CODE && !isEmptyRole(Role);
}

bool NOSObjectFile::isSectionBSS(DataRefImpl Sec) const {
  return isEmptyRole(getNOSSection(Sec.d.a).role);
}

bool NOSObjectFile::isSectionVirtual(DataRefImpl Sec) const {
  return isEmptyRole(getNOSSection(Sec.d.a).role);
}

bool NOSObjectFile::isSectionWritable(DataRefImpl Sec) const {
  uint32_t Role = getNOSSection(Sec.d.a).role;
  return Role == NOS_ROLE_DATA || Role == NOS_ROLE_ZERO ||
         Role == NOS_ROLE_TLS_DATA || Role == NOS_ROLE_TLS_ZERO;
}

bool NOSObjectFile::isDebugSection(DataRefImpl Sec) const {
  return getNOSSection(Sec.d.a).role == NOS_ROLE_DEBUG;
}

relocation_iterator NOSObjectFile::section_rel_begin(DataRefImpl Sec) const {
  DataRefImpl Rel;
  Rel.d.a = getNOSSection(Sec.d.a).relocation_first;
  return relocation_iterator(RelocationRef(Rel, this));
}

relocation_iterator NOSObjectFile::section_rel_end(DataRefImpl Sec) const {
  nos_section C = getNOSSection(Sec.d.a);
  DataRefImpl Rel;
  Rel.d.a = C.relocation_first + C.relocation_count;
  return relocation_iterator(RelocationRef(Rel, this));
}

//===----------------------------------------------------------------------===//
// リロケーション
//===----------------------------------------------------------------------===//

void NOSObjectFile::moveRelocationNext(DataRefImpl &Rel) const { Rel.d.a++; }

uint64_t NOSObjectFile::getRelocationOffset(DataRefImpl Rel) const {
  return getNOSRelocation(Rel.d.a).offset;
}

symbol_iterator NOSObjectFile::getRelocationSymbol(DataRefImpl Rel) const {
  DataRefImpl Symb;
  Symb.d.a = getNOSRelocation(Rel.d.a).symbol;
  return symbol_iterator(SymbolRef(Symb, this));
}

uint64_t NOSObjectFile::getRelocationType(DataRefImpl Rel) const {
  return getNOSRelocation(Rel.d.a).kind;
}

void NOSObjectFile::getRelocationTypeName(DataRefImpl Rel,
                                          SmallVectorImpl<char> &Result) const {
  StringRef Name = nosX86_64RelocationName(getNOSRelocation(Rel.d.a).kind);
  Result.append(Name.begin(), Name.end());
}
