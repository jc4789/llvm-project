//===- NOSImageFile.cpp - .NOS image slice --------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// イメージのスライス（nos.h の struct nos_image）を、道具が読む ObjectFile として
// 見せる。見せ方は NOS.h の頭。セクションの DataRefImpl の d.a は Sections の番号、
// リロケーションは d.a がセクション、d.b がその中の番号（ベースリロケーションが先、
// インポートが後）。
//
//===----------------------------------------------------------------------===//

#include "NOSRead.h"
#include "llvm/MC/MCSectionNOS.h"
#include "llvm/Object/Error.h"
#include "llvm/Object/NOS.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;
using namespace llvm::object;
using namespace llvm::object::nos;

static const TableRule ImageRules[] = {
    {},
    /* NOS_IMAGE_STRINGS */ {0, false, false, false},
    /* NOS_IMAGE_RELOCATIONS */ {NOS_MIN_RELOCATION_RUN, true, false, false},
    /* NOS_IMAGE_RELOCATION_DATA */ {0, true, false, false},
    /* NOS_IMAGE_REQUIRES */ {NOS_MIN_PROVIDER, true, false, false},
    /* NOS_IMAGE_IMPORTS */ {NOS_MIN_IMPORT, true, false, false},
    /* NOS_IMAGE_PROVIDES */ {NOS_MIN_PROVIDER, false, false, false},
    /* NOS_IMAGE_EXPORTS */ {NOS_MIN_EXPORT, false, false, false},
    /* NOS_IMAGE_DRIVER */ {NOS_MIN_DRIVER, false, false, true},
    /* NOS_IMAGE_RULES */ {NOS_MIN_RULE_TERM, false, false, false},
    /* NOS_IMAGE_KERNEL */ {NOS_MIN_KERNEL, true, false, false},
    /* NOS_IMAGE_NAMES */ {NOS_MIN_NAME, false, true, false},
    /* NOS_IMAGE_NAME_STRINGS */ {0, false, true, false},
    /* NOS_IMAGE_BLOBS */ {NOS_MIN_BLOB, false, false, false},
    /* NOS_IMAGE_BLOB_DATA */ {0, false, false, false},
    /* NOS_IMAGE_FORWARDS */ {NOS_MIN_FORWARD, true, false, false},
    /* NOS_IMAGE_REPLACEMENTS */ {NOS_MIN_REPLACEMENT, true, false, false},
    /* NOS_IMAGE_TLS_ARGUMENTS */ {NOS_MIN_TLS_ARGUMENT, true, false, false},
    /* NOS_IMAGE_STACK_SIZES */ {NOS_MIN_STACK_SIZE, false, true, false},
};
static_assert(std::size(ImageRules) == NOS_IMAGE_STACK_SIZES + 1,
              "イメージのテーブルの決まり");

/// リージョンの種類の名前（nos dump と同じ）。
static StringRef regionName(uint32_t Kind) {
  switch (static_cast<nos_region_kind>(Kind)) {
  case NOS_REGION_CODE:
    return "CODE";
  case NOS_REGION_CONSTANT:
    return "CONSTANT";
  case NOS_REGION_RELOCATED:
    return "RELOCATED";
  case NOS_REGION_DATA:
    return "DATA";
  }
  llvm_unreachable("buildSections が種類を確かめている");
}

Expected<std::unique_ptr<NOSImageFile>>
NOSImageFile::create(MemoryBufferRef Buffer, uint32_t Index) {
  Expected<NOSFile> File = NOSFile::create(Buffer);
  if (!File)
    return File.takeError();
  if (File->kind() < NOS_KIND_PROGRAM)
    return createError("イメージのファイルではない");
  if (Index >= File->sliceCount())
    return createError("スライス " + Twine(Index) + " がない");
  Expected<ArrayRef<uint8_t>> Slice = File->sliceBytes(Index);
  if (!Slice)
    return Slice.takeError();
  Expected<nos_image> H =
      readSliceHead<nos_image>(*Slice, File->slice(Index).head, NOS_MIN_IMAGE);
  if (!H)
    return H.takeError();
  std::unique_ptr<NOSImageFile> I(new NOSImageFile(Buffer, *Slice, *H));
  if (Error E = I->checkHead())
    return std::move(E);
  if (Error E = readTableList(*Slice, H->tables, H->table_count, H->table_bytes,
                              ImageRules, I->Tables, I->DwarfTables))
    return std::move(E);
  if (Error E = I->buildSections())
    return std::move(E);
  if (Error E = I->readRelocationRuns())
    return std::move(E);
  if (Error E = I->readImports())
    return std::move(E);
  if (Error E = I->readNamesAndExports())
    return std::move(E);
  if (Error E = I->checkUnwind())
    return std::move(E);
  return std::move(I);
}

Error NOSImageFile::checkHead() const {
  if (Head.page_shift < 12 || Head.page_shift > 30)
    return createError("ページの大きさ");
  if (Head.region_bytes < NOS_MIN_REGION || Head.region_bytes % 8 ||
      !arrayWithin(Head.regions, Head.region_count, Head.region_bytes, 8,
                   Slice.size()))
    return createError("リージョンの配列");
  if (Error E = checkTableArray(Head.table_count, Head.table_bytes,
                                Head.tables, Slice.size()))
    return E;
  uint64_t Page = uint64_t(1) << Head.page_shift;
  if (!isPowerOf2_64(Head.align) || Head.align < Page)
    return createError("ベースのアラインメント");
  if (!Head.span || Head.span % Page)
    return createError("アドレス範囲の長さ");
  return checkFeatures(Slice, Head.features, Head.feature_count);
}

ArrayRef<uint8_t> NOSImageFile::getImageContents(uint64_t Address,
                                                 uint64_t Bytes) const {
  for (uint32_t I = 0; I < RegionSections; I++) {
    const ImageSection &S = Sections[I];
    if (S.Kind != ImageSection::RegionContents || Address < S.Address ||
        Address - S.Address > S.Contents.size() ||
        Bytes > S.Contents.size() - (Address - S.Address))
      continue;
    return S.Contents.slice(Address - S.Address, Bytes);
  }
  return {};
}

/// ヘッダーの unwind（巻き戻しの記録 struct nos_unwind の並び。common/nos.h）を
/// 確かめる：CONSTANT の中で 8 に揃い、大きさは記録の倍数。記録は start の昇順で
/// 重ならず、長さは 0 でなく、範囲と言語の表はイメージの中にある。frame の
/// bit 2〜1 は 0、saved は 0 か 2 以上。
Error NOSImageFile::checkUnwind() const {
  const nos_range &U = Head.unwind;
  auto Bad = [&](const Twine &Why) {
    return createError("巻き戻しの記録：" + Why);
  };
  if (!U.bytes)
    return U.address ? Bad("空なのに場所がある") : Error::success();
  if (U.address % 8 || U.bytes % sizeof(nos_unwind))
    return Bad("8 に揃わないか、大きさが 80 byte の倍数でない");
  std::optional<uint32_t> S = sectionAt(U.address);
  if (!S || Sections[*S].Kind != ImageSection::RegionContents ||
      Sections[*S].RegionKind != NOS_REGION_CONSTANT)
    return Bad("CONSTANT の中にない");
  ArrayRef<uint8_t> Records = getImageContents(U.address, U.bytes);
  if (Records.empty())
    return Bad("リージョンの中身に収まらない");
  uint64_t Count = U.bytes / sizeof(nos_unwind), LastEnd = 0;
  for (uint64_t I = 0; I < Count; I++) {
    auto R = readKnown<nos_unwind>(Records, I * sizeof(nos_unwind),
                                   sizeof(nos_unwind));
    auto BadAt = [&](const char *Why) {
      return Bad("記録 " + Twine(I) + "：" + Why);
    };
    if (!R.length || !within(R.start, R.length, Head.span))
      return BadAt("範囲がイメージの外か空");
    if (R.start < LastEnd)
      return BadAt("start の昇順でないか、前の記録と重なる");
    LastEnd = R.start + R.length;
    if (R.frame & 6)
      return BadAt("frame の bit 2〜1 が 0 でない");
    for (uint64_t Slot : R.saved)
      if (Slot == 1)
        return BadAt("saved に 1（戻りのアドレスの場所）がある");
    if (R.language && (R.language % 8 || !within(R.language, 
                                                  sizeof(nos_unwind_language),
                                                  Head.span)))
      return BadAt("言語の表がイメージの外か 8 に揃わない");
  }
  return Error::success();
}

nos_region NOSImageFile::region(uint32_t Index) const {
  return readKnown<nos_region>(
      Slice, Head.regions + uint64_t(Index) * Head.region_bytes,
      Head.region_bytes);
}

template <class T> T NOSImageFile::entry(uint32_t Table, uint64_t Index) const {
  const NOSTable &T_ = Tables[Table];
  return readKnown<T>(Slice, T_.Offset + Index * T_.EntryBytes, T_.EntryBytes);
}

StringRef NOSImageFile::string(uint32_t Table, uint32_t Offset) const {
  return stringAt(tableBytes(Slice, Tables[Table]), Offset);
}

bool NOSImageFile::isString(uint32_t Table, uint32_t Offset) const {
  return nos::isString(tableBytes(Slice, Tables[Table]), Offset);
}

/// リージョンをアドレスの昇順のセクション（中身の部分と 0 の部分）にし、DWARF の
/// テーブルを後ろに足す。
Error NOSImageFile::buildSections() {
  uint64_t Page = uint64_t(1) << Head.page_shift;
  uint64_t NextAddress = 0, NextFile = 0;
  for (uint32_t I = 0; I < Head.region_count; I++) {
    nos_region R = region(I);
    auto Bad = [&](const char *Why) {
      return createError("リージョン " + Twine(I) + "：" + Why);
    };
    if (R.kind < NOS_REGION_CODE || R.kind > NOS_REGION_DATA ||
        (R.flags & 0xFFFFu))
      return Bad("種類");
    if (R.address % Page || R.address < NextAddress || !R.memory_bytes)
      return Bad("アドレス");
    if (!within(R.address, R.memory_bytes, Head.span))
      return Bad("アドレス範囲の外");
    if (R.kind == NOS_REGION_DATA ? R.file_bytes > R.memory_bytes
                                  : R.file_bytes != R.memory_bytes)
      return Bad("ファイルの中の大きさ");
    if (R.file_bytes) {
      if (R.file_offset % Page || R.file_offset < NextFile ||
          !within(R.file_offset, R.file_bytes, Slice.size()))
        return Bad("ファイルの中の位置");
      NextFile = R.file_offset + R.file_bytes;
      Sections.push_back({ImageSection::RegionContents, I, R.kind,
                          regionName(R.kind).str(), R.address, R.file_bytes,
                          Slice.slice(R.file_offset, R.file_bytes)});
    }
    if (R.memory_bytes > R.file_bytes)
      Sections.push_back({ImageSection::RegionZero, I, R.kind, "ZERO",
                          R.address + R.file_bytes,
                          R.memory_bytes - R.file_bytes, {}});
    // span はページの倍数なので、切り上げても span を超えない
    NextAddress = alignTo(R.address + R.memory_bytes, Page);
  }
  RegionSections = Sections.size();
  for (uint32_t Part = NOS_DWARF_INFO; Part <= NOS_DWARF_PUBTYPES; Part++) {
    const NOSTable &T = DwarfTables[Part];
    if (T.Present)
      Sections.push_back({ImageSection::Dwarf, 0, 0,
                          (".debug_" + NOS::dwarfPartName(Part)).str(), 0,
                          T.Bytes, Slice.slice(T.Offset, T.Bytes)});
  }
  return Error::success();
}

/// ベースリロケーションの run を全部確かめ、リージョンの中身のセクションにつなぐ。
/// 道具は全部のエントリーを読むので、ページごとの値もここで確かめる。
Error NOSImageFile::readRelocationRuns() {
  const NOSTable &Runs = Tables[NOS_IMAGE_RELOCATIONS];
  if (!Runs.Present)
    return Error::success();
  if (!Tables[NOS_IMAGE_RELOCATION_DATA].Present)
    return createError("RELOCATION_DATA がない");
  ArrayRef<uint8_t> Data = arrayRefFromStringRef(
      tableBytes(Slice, Tables[NOS_IMAGE_RELOCATION_DATA]));
  uint64_t Page = uint64_t(1) << Head.page_shift;
  int64_t LastRegion = -1;
  for (uint64_t I = 0; I < Runs.count(); I++) {
    auto Run = entry<nos_relocation_run>(NOS_IMAGE_RELOCATIONS, I);
    auto Bad = [&](const char *Why) {
      return createError("リロケーションの run " + Twine(I) + "：" + Why);
    };
    if (Run.kind != NOS_RELOCATE_ADD64 || Head.page_shift > 16)
      return Bad("種類");
    if (int64_t(Run.region) <= LastRegion)
      return Bad("リージョンの昇順でない");
    LastRegion = Run.region;
    if (Run.region >= Head.region_count)
      return Bad("リージョン");
    nos_region R = region(Run.region);
    if (R.kind != NOS_REGION_RELOCATED && R.kind != NOS_REGION_DATA)
      return Bad("リロケーションを持てないリージョン");
    uint64_t Pages = divideCeil(R.file_bytes, Page);
    if (!arrayWithin(Run.pages, Pages + 1, 4, 4, Data.size()))
      return Bad("ページの索引");
    auto Start = [&](uint64_t P) {
      return readKnown<uint32_t>(Data, Run.pages + 4 * P, 4);
    };
    uint64_t Total = Start(Pages);
    if (Start(0) || !arrayWithin(Run.entries, Total, 2, 2, Data.size()))
      return Bad("オフセットの配列");
    for (uint64_t P = 0; P < Pages; P++) {
      uint64_t First = Start(P), End = Start(P + 1);
      uint64_t InPage = P + 1 < Pages || R.file_bytes % Page == 0
                            ? Page
                            : R.file_bytes % Page;
      if (End < First || End > Total)
        return Bad("ページの索引が昇順でない");
      for (uint64_t K = First; K < End; K++) {
        uint16_t Offset = readKnown<uint16_t>(Data, Run.entries + 2 * K, 2);
        if ((K > First &&
             Offset <= readKnown<uint16_t>(Data, Run.entries + 2 * K - 2, 2)) ||
            Offset + 8u > InPage)
          return Bad("ページの中のオフセット");
      }
    }
    for (uint32_t S = 0; S < RegionSections; S++)
      if (Sections[S].Kind == ImageSection::RegionContents &&
          Sections[S].Region == Run.region) {
        Sections[S].Run = Run;
        Sections[S].BaseCount = Total;
      }
  }
  return Error::success();
}

/// インポートを確かめ、slot を含むリージョンの中身のセクションにつなぐ。
Error NOSImageFile::readImports() {
  const NOSTable &Imports = Tables[NOS_IMAGE_IMPORTS];
  for (uint64_t I = 0; I < Imports.count(); I++) {
    auto Im = entry<nos_import>(NOS_IMAGE_IMPORTS, I);
    auto Bad = [&](const char *Why) {
      return createError("インポート " + Twine(I) + "：" + Why);
    };
    if (Im.flags & 0xFFFFu & ~(NOS_IMPORT_WEAK | NOS_IMPORT_OWN))
      return Bad("旗");
    // 自分の提供者へのインポートは PROVIDES の番号（nos.h の NOS_IMPORT_OWN）
    if (Im.provider >= Tables[(Im.flags & NOS_IMPORT_OWN) ? NOS_IMAGE_PROVIDES
                                                          : NOS_IMAGE_REQUIRES]
                           .count())
      return Bad("プロバイダー");
    if (!isString(NOS_IMAGE_STRINGS, Im.name))
      return Bad("名前");
    std::optional<uint32_t> S = sectionAt(Im.slot);
    if (Im.slot % 8 || !S ||
        Sections[*S].Kind != ImageSection::RegionContents ||
        (Sections[*S].RegionKind != NOS_REGION_RELOCATED &&
         Sections[*S].RegionKind != NOS_REGION_DATA) ||
        !within(Im.slot - Sections[*S].Address, 8, Sections[*S].Bytes))
      return Bad("スロット");
    Sections[*S].Imports.push_back(I);
  }
  for (ImageSection &S : Sections)
    llvm::sort(S.Imports, [&](uint32_t A, uint32_t B) {
      return entry<nos_import>(NOS_IMAGE_IMPORTS, A).slot <
             entry<nos_import>(NOS_IMAGE_IMPORTS, B).slot;
    });
  return Error::success();
}

/// 関数名とエクスポートを確かめ、同じ名前と番地のエクスポートがある関数名を
/// シンボルの表から除く（大きさはエクスポートに移す）。
Error NOSImageFile::readNamesAndExports() {
  uint64_t NameCount = Tables[NOS_IMAGE_NAMES].count();
  SkippedNames.resize(NameCount);
  uint64_t LastStart = 0;
  for (uint64_t I = 0; I < NameCount; I++) {
    auto N = entry<nos_name>(NOS_IMAGE_NAMES, I);
    if (!isString(NOS_IMAGE_NAME_STRINGS, N.name) || N.start < LastStart)
      return createError("関数名 " + Twine(I));
    LastStart = N.start;
    if (N.flags & 0xFFFFu) // 知らない旗の関数名は使わない（nos_image_name）
      SkippedNames.set(I);
  }
  uint64_t ExportCount = Tables[NOS_IMAGE_EXPORTS].count();
  ExportBytes.assign(ExportCount, 0);
  nos_export Last = {};
  for (uint64_t I = 0; I < ExportCount; I++) {
    auto Ex = entry<nos_export>(NOS_IMAGE_EXPORTS, I);
    auto Bad = [&](const char *Why) {
      return createError("エクスポート " + Twine(I) + "：" + Why);
    };
    if (Ex.provider >= Tables[NOS_IMAGE_PROVIDES].count())
      return Bad("プロバイダー");
    if (!isString(NOS_IMAGE_STRINGS, Ex.name))
      return Bad("名前");
    if (!within(Ex.address, 1, Head.span))
      return Bad("アドレス");
    StringRef Name = string(NOS_IMAGE_STRINGS, Ex.name);
    if (I && (Ex.provider < Last.provider ||
              (Ex.provider == Last.provider &&
               string(NOS_IMAGE_STRINGS, Last.name).compare(Name) >= 0)))
      return Bad("(provider, 名前) の昇順でない");
    Last = Ex;
    // NAMES は start の昇順：同じ番地の関数名の始まりを二分探索する
    uint64_t Lo = 0, Hi = NameCount;
    while (Lo < Hi) {
      uint64_t Mid = Lo + (Hi - Lo) / 2;
      if (entry<nos_name>(NOS_IMAGE_NAMES, Mid).start < Ex.address)
        Lo = Mid + 1;
      else
        Hi = Mid;
    }
    for (uint64_t K = Lo; K < NameCount; K++) {
      auto N = entry<nos_name>(NOS_IMAGE_NAMES, K);
      if (N.start != Ex.address)
        break;
      if (string(NOS_IMAGE_NAME_STRINGS, N.name) == Name) {
        SkippedNames.set(K);
        ExportBytes[I] = N.bytes;
      }
    }
  }
  return Error::success();
}

std::optional<uint32_t> NOSImageFile::sectionAt(uint64_t Address) const {
  // リージョンのセクションはアドレスの昇順で重ならない
  uint32_t Lo = 0, Hi = RegionSections;
  while (Lo < Hi) {
    uint32_t Mid = Lo + (Hi - Lo) / 2;
    const ImageSection &S = Sections[Mid];
    if (Address < S.Address)
      Hi = Mid;
    else if (Address - S.Address >= S.Bytes)
      Lo = Mid + 1;
    else
      return Mid;
  }
  return std::nullopt;
}

section_iterator
NOSImageFile::sectionIterator(std::optional<uint32_t> Index) const {
  if (!Index)
    return section_end();
  DataRefImpl Sec;
  Sec.d.a = *Index;
  return section_iterator(SectionRef(Sec, this));
}

//===----------------------------------------------------------------------===//
// シンボル
//===----------------------------------------------------------------------===//

uint64_t NOSImageFile::symbolCount(uint32_t Table) const {
  switch (static_cast<SymbolTable>(Table)) {
  case NamesTable:
    return Tables[NOS_IMAGE_NAMES].count();
  case ExportsTable:
    return Tables[NOS_IMAGE_EXPORTS].count();
  case ImportsTable:
    return Tables[NOS_IMAGE_IMPORTS].count();
  case EndTable:
    return 0;
  }
  llvm_unreachable("シンボルの表は四つ");
}

void NOSImageFile::skipToSymbol(DataRefImpl &Symb) const {
  // 1 回ごとに (d.a, d.b) が進み、EndTable で止まる
  while (Symb.d.a != EndTable) {
    if (Symb.d.b >= symbolCount(Symb.d.a)) {
      Symb.d.a++;
      Symb.d.b = 0;
    } else if (Symb.d.a == NamesTable && SkippedNames[Symb.d.b]) {
      Symb.d.b++;
    } else {
      return;
    }
  }
  Symb.d.b = 0;
}

void NOSImageFile::moveSymbolNext(DataRefImpl &Symb) const {
  Symb.d.b++;
  skipToSymbol(Symb);
}

basic_symbol_iterator NOSImageFile::symbol_begin() const {
  DataRefImpl Symb;
  Symb.d.a = NamesTable;
  Symb.d.b = 0;
  skipToSymbol(Symb);
  return basic_symbol_iterator(SymbolRef(Symb, this));
}

basic_symbol_iterator NOSImageFile::symbol_end() const {
  DataRefImpl Symb;
  Symb.d.a = EndTable;
  Symb.d.b = 0;
  return basic_symbol_iterator(SymbolRef(Symb, this));
}

Expected<uint32_t> NOSImageFile::getSymbolFlags(DataRefImpl Symb) const {
  switch (static_cast<SymbolTable>(Symb.d.a)) {
  case NamesTable:
    return SymbolRef::SF_None;
  case ExportsTable:
    return SymbolRef::SF_Global | SymbolRef::SF_Exported;
  case ImportsTable:
    return SymbolRef::SF_Global | SymbolRef::SF_Undefined;
  case EndTable:
    break;
  }
  llvm_unreachable("symbol_end のシンボルは読まない");
}

Expected<StringRef> NOSImageFile::getSymbolName(DataRefImpl Symb) const {
  switch (static_cast<SymbolTable>(Symb.d.a)) {
  case NamesTable:
    return string(NOS_IMAGE_NAME_STRINGS,
                  entry<nos_name>(NOS_IMAGE_NAMES, Symb.d.b).name);
  case ExportsTable:
    return string(NOS_IMAGE_STRINGS,
                  entry<nos_export>(NOS_IMAGE_EXPORTS, Symb.d.b).name);
  case ImportsTable:
    return string(NOS_IMAGE_STRINGS,
                  entry<nos_import>(NOS_IMAGE_IMPORTS, Symb.d.b).name);
  case EndTable:
    break;
  }
  llvm_unreachable("symbol_end のシンボルは読まない");
}

Expected<uint64_t> NOSImageFile::getSymbolAddress(DataRefImpl Symb) const {
  return getSymbolValueImpl(Symb);
}

uint64_t NOSImageFile::getSymbolValueImpl(DataRefImpl Symb) const {
  switch (static_cast<SymbolTable>(Symb.d.a)) {
  case NamesTable:
    return entry<nos_name>(NOS_IMAGE_NAMES, Symb.d.b).start;
  case ExportsTable:
    return entry<nos_export>(NOS_IMAGE_EXPORTS, Symb.d.b).address;
  case ImportsTable:
    return 0;
  case EndTable:
    break;
  }
  llvm_unreachable("symbol_end のシンボルは読まない");
}

uint64_t NOSImageFile::getCommonSymbolSizeImpl(DataRefImpl Symb) const {
  llvm_unreachable(".NOS のシンボルは共通シンボルにならない");
}

uint64_t NOSImageFile::getSymbolSize(DataRefImpl Symb) const {
  switch (static_cast<SymbolTable>(Symb.d.a)) {
  case NamesTable:
    return entry<nos_name>(NOS_IMAGE_NAMES, Symb.d.b).bytes;
  case ExportsTable:
    return ExportBytes[Symb.d.b];
  case ImportsTable:
    return 0;
  case EndTable:
    break;
  }
  llvm_unreachable("symbol_end のシンボルは読まない");
}

Expected<SymbolRef::Type> NOSImageFile::getSymbolType(DataRefImpl Symb) const {
  switch (static_cast<SymbolTable>(Symb.d.a)) {
  case NamesTable:
    return SymbolRef::ST_Function;
  case ExportsTable: {
    std::optional<uint32_t> S = sectionAt(getSymbolValueImpl(Symb));
    return S && Sections[*S].RegionKind == NOS_REGION_CODE
               ? SymbolRef::ST_Function
               : SymbolRef::ST_Data;
  }
  case ImportsTable:
    return SymbolRef::ST_Unknown;
  case EndTable:
    break;
  }
  llvm_unreachable("symbol_end のシンボルは読まない");
}

Expected<section_iterator>
NOSImageFile::getSymbolSection(DataRefImpl Symb) const {
  if (Symb.d.a == ImportsTable)
    return section_end();
  return sectionIterator(sectionAt(getSymbolValueImpl(Symb)));
}

//===----------------------------------------------------------------------===//
// セクション
//===----------------------------------------------------------------------===//

section_iterator NOSImageFile::section_begin() const {
  DataRefImpl Sec;
  Sec.d.a = 0;
  return section_iterator(SectionRef(Sec, this));
}

section_iterator NOSImageFile::section_end() const {
  DataRefImpl Sec;
  Sec.d.a = Sections.size();
  return section_iterator(SectionRef(Sec, this));
}

void NOSImageFile::moveSectionNext(DataRefImpl &Sec) const { Sec.d.a++; }

Expected<StringRef> NOSImageFile::getSectionName(DataRefImpl Sec) const {
  return StringRef(Sections[Sec.d.a].Name);
}

uint64_t NOSImageFile::getSectionAddress(DataRefImpl Sec) const {
  return Sections[Sec.d.a].Address;
}

uint64_t NOSImageFile::getSectionSize(DataRefImpl Sec) const {
  return Sections[Sec.d.a].Bytes;
}

Expected<ArrayRef<uint8_t>>
NOSImageFile::getSectionContents(DataRefImpl Sec) const {
  return Sections[Sec.d.a].Contents;
}

uint64_t NOSImageFile::getSectionAlignment(DataRefImpl Sec) const {
  return Sections[Sec.d.a].Kind == ImageSection::Dwarf
             ? 1
             : uint64_t(1) << Head.page_shift;
}

bool NOSImageFile::isSectionText(DataRefImpl Sec) const {
  const ImageSection &S = Sections[Sec.d.a];
  return S.Kind == ImageSection::RegionContents &&
         S.RegionKind == NOS_REGION_CODE;
}

bool NOSImageFile::isSectionData(DataRefImpl Sec) const {
  const ImageSection &S = Sections[Sec.d.a];
  return S.Kind == ImageSection::RegionContents &&
         S.RegionKind != NOS_REGION_CODE;
}

bool NOSImageFile::isSectionBSS(DataRefImpl Sec) const {
  return Sections[Sec.d.a].Kind == ImageSection::RegionZero;
}

bool NOSImageFile::isSectionVirtual(DataRefImpl Sec) const {
  return Sections[Sec.d.a].Kind == ImageSection::RegionZero;
}

bool NOSImageFile::isSectionWritable(DataRefImpl Sec) const {
  return Sections[Sec.d.a].RegionKind == NOS_REGION_DATA;
}

bool NOSImageFile::isDebugSection(DataRefImpl Sec) const {
  return Sections[Sec.d.a].Kind == ImageSection::Dwarf;
}

relocation_iterator NOSImageFile::section_rel_begin(DataRefImpl Sec) const {
  DataRefImpl Rel;
  Rel.d.a = Sec.d.a;
  Rel.d.b = 0;
  return relocation_iterator(RelocationRef(Rel, this));
}

relocation_iterator NOSImageFile::section_rel_end(DataRefImpl Sec) const {
  const ImageSection &S = Sections[Sec.d.a];
  DataRefImpl Rel;
  Rel.d.a = Sec.d.a;
  Rel.d.b = S.BaseCount + S.Imports.size();
  return relocation_iterator(RelocationRef(Rel, this));
}

//===----------------------------------------------------------------------===//
// リロケーション
//===----------------------------------------------------------------------===//

uint64_t NOSImageFile::baseRelocationAddress(const ImageSection &S,
                                             uint64_t K) const {
  ArrayRef<uint8_t> Data = arrayRefFromStringRef(
      tableBytes(Slice, Tables[NOS_IMAGE_RELOCATION_DATA]));
  uint64_t Page = uint64_t(1) << Head.page_shift;
  auto Start = [&](uint64_t P) {
    return readKnown<uint32_t>(Data, S.Run->pages + 4 * P, 4);
  };
  // start[p] <= K の一番大きい p（空のページは start が次と同じ）
  uint64_t Lo = 0, Hi = divideCeil(S.Bytes, Page);
  while (Hi - Lo > 1) {
    uint64_t Mid = Lo + (Hi - Lo) / 2;
    if (Start(Mid) <= K)
      Lo = Mid;
    else
      Hi = Mid;
  }
  uint16_t Offset = readKnown<uint16_t>(Data, S.Run->entries + 2 * K, 2);
  return S.Address + Lo * Page + Offset;
}

void NOSImageFile::moveRelocationNext(DataRefImpl &Rel) const { Rel.d.b++; }

uint64_t NOSImageFile::getRelocationOffset(DataRefImpl Rel) const {
  const ImageSection &S = Sections[Rel.d.a];
  if (Rel.d.b < S.BaseCount)
    return baseRelocationAddress(S, Rel.d.b);
  return entry<nos_import>(NOS_IMAGE_IMPORTS, S.Imports[Rel.d.b - S.BaseCount])
      .slot;
}

symbol_iterator NOSImageFile::getRelocationSymbol(DataRefImpl Rel) const {
  const ImageSection &S = Sections[Rel.d.a];
  if (Rel.d.b < S.BaseCount)
    return symbol_end();
  DataRefImpl Symb;
  Symb.d.a = ImportsTable;
  Symb.d.b = S.Imports[Rel.d.b - S.BaseCount];
  return symbol_iterator(SymbolRef(Symb, this));
}

uint64_t NOSImageFile::getRelocationType(DataRefImpl Rel) const {
  const ImageSection &S = Sections[Rel.d.a];
  return Rel.d.b < S.BaseCount ? S.Run->kind : ImportRelocation;
}

void NOSImageFile::getRelocationTypeName(DataRefImpl Rel,
                                         SmallVectorImpl<char> &Result) const {
  StringRef Name =
      getRelocationType(Rel) == ImportRelocation ? "IMPORT" : "ADD64";
  Result.append(Name.begin(), Name.end());
}

int64_t NOSImageFile::getRelocationAddend(DataRefImpl Rel) const {
  const ImageSection &S = Sections[Rel.d.a];
  if (Rel.d.b < S.BaseCount) // ベース 0 での値（readRelocationRuns が範囲を確かめた）
    return support::endian::read64le(
        S.Contents.data() + (baseRelocationAddress(S, Rel.d.b) - S.Address));
  return entry<nos_import>(NOS_IMAGE_IMPORTS, S.Imports[Rel.d.b - S.BaseCount])
      .addend;
}
