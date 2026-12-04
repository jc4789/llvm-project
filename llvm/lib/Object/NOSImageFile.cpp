//===- NOSImageFile.cpp - Nocturne .NOS images ----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// イメージ（docs/nos.md の 3 章）。一つのファイルが全部のアーキテクチャーのコードを持ち、読む側は共通の物と自分の
// アーキテクチャーの物だけを見る（3.1、7 章）。NOSImage がファイルの全体で、NOSImageFile が一つのアーキテクチャーから見た
// ObjectFile である。ファイルは NOSFile（common/nos_read.h の nos_read）が確かめた物である。
//
//===----------------------------------------------------------------------===//

#include "llvm/Object/Error.h"
#include "llvm/Object/NOS.h"

using namespace llvm;
using namespace llvm::object;

//===----------------------------------------------------------------------===//
// イメージの全体
//===----------------------------------------------------------------------===//

Expected<std::unique_ptr<NOSImage>> NOSImage::create(MemoryBufferRef Source) {
  Expected<NOSFile> File = NOSFile::read(Source);
  if (!File)
    return File.takeError();
  if (!File->isImage())
    return createStringError(object_error::invalid_file_type,
                             "%s：%s のファイルで、イメージでない",
                             Source.getBufferIdentifier().str().c_str(),
                             getNOSKindName(File->kind()).c_str());
  return std::unique_ptr<NOSImage>(new NOSImage(Source, std::move(*File)));
}

NOSImage::NOSImage(MemoryBufferRef Source, NOSFile File)
    : Binary(ID_NOSImage, Source), File(std::move(File)) {}

std::unique_ptr<NOSImageFile> NOSImage::getArchitecture(uint64_t Index) const {
  assert(Index < getNumberOfArchitectures() && "ARCHITECTURES の外");
  return std::unique_ptr<NOSImageFile>(
      new NOSImageFile(getMemoryBufferRef(), File, Index));
}

Expected<std::unique_ptr<NOSImageFile>>
NOSImage::getArchitecture(StringRef Name) const {
  uint64_t Index = File.findArchitecture(Name);
  if (Index == NOS_NO_INDEX)
    return createStringError(object_error::arch_not_found,
                             "%s：アーキテクチャー %s のコードを持たない",
                             getFileName().str().c_str(), Name.str().c_str());
  return getArchitecture(Index);
}

//===----------------------------------------------------------------------===//
// 一つのアーキテクチャーから見たイメージ
//===----------------------------------------------------------------------===//

NOSImageFile::NOSImageFile(MemoryBufferRef Source, NOSFile F,
                           uint64_t Architecture)
    : NOSObjectFileBase(ID_NOSImageFile, Source, std::move(F), Architecture) {
  NOSSpan<nos_region> All = File.regions();
  for (uint64_t I = 0; I < All.size(); ++I)
    if (All[I].architecture == NOS_NO_INDEX ||
        All[I].architecture == Architecture)
      Regions.push_back(I);

  NOSSpan<nos_export> Exports = File.table<nos_export>(NOS_TABLE_EXPORTS);
  NOSSpan<nos_export_address> Addresses =
      table<nos_export_address>(NOS_TABLE_EXPORT_ADDRESSES);
  NOSSpan<nos_choice> Choices = table<nos_choice>(NOS_TABLE_CHOICES);
  for (uint64_t E = 0; E < Exports.size(); ++E) {
    uint64_t Address = getExportAddress(E);
    Symbols.push_back({NOSImageSymbol::Export, E, NOS_NO_INDEX, Address,
                       findSection(Address)});
    if (!(Addresses[E].flags & NOS_EXPORT_ADDRESS_WORD))
      continue;
    const nos_path *P = findPath(Addresses[E].offset);
    // 範囲の最後は下限の道で、エクスポートの番地がそれを指す
    for (uint64_t C = P->choice_first;
         C + 1 < P->choice_first + P->choice_count; ++C)
      Symbols.push_back({NOSImageSymbol::Path, E, C, Choices[C].entry,
                         findSection(Choices[C].entry)});
  }

  NOSSpan<nos_import> Imports = table<nos_import>(NOS_TABLE_IMPORTS);
  for (uint64_t I = 0; I < Imports.size(); ++I)
    Symbols.push_back(
        {NOSImageSymbol::Import, I, NOS_NO_INDEX, 0, NOS_NO_INDEX});
}

const nos_path *NOSImageFile::findPath(uint64_t Word) const {
  const auto *P = static_cast<const nos_path *>(
      nos_find_start(table<nos_path>(NOS_TABLE_PATHS).raw(), Word));
  return P && P->word == Word ? P : nullptr;
}

uint64_t NOSImageFile::getExportAddress(uint64_t Export) const {
  const nos_export_address &A =
      table<nos_export_address>(NOS_TABLE_EXPORT_ADDRESSES)[Export];
  if (!(A.flags & NOS_EXPORT_ADDRESS_WORD))
    return A.offset;
  const nos_path *P = findPath(A.offset);
  return table<nos_choice>(
             NOS_TABLE_CHOICES)[P->choice_first + P->choice_count - 1]
      .entry;
}

uint64_t NOSImageFile::findSection(uint64_t Position) const {
  const nos_region *G = nos_region_find(&File.raw(), Architecture, Position, 1);
  if (!G)
    return NOS_NO_INDEX;
  return static_cast<uint64_t>(
      llvm::lower_bound(Regions, File.regions().indexOf(*G)) - Regions.begin());
}

StringRef NOSImageFile::getSymbolShape(DataRefImpl Symb) const {
  const NOSImageSymbol &S = getImageSymbol(Symb);
  if (S.Kind == NOSImageSymbol::Import)
    return File.key(&table<nos_import>(NOS_TABLE_IMPORTS)[S.Entry]).Shape;
  return File.key(&File.table<nos_export>(NOS_TABLE_EXPORTS)[S.Entry]).Shape;
}

bool NOSImageFile::isSectionWritable(DataRefImpl Sec) const {
  return nos_rule_region(getRegion(Sec).kind)->flags & NOS_REGION_RULE_WRITE;
}

bool NOSImageFile::isSectionExecutable(DataRefImpl Sec) const {
  return nos_rule_region(getRegion(Sec).kind)->flags & NOS_REGION_RULE_EXECUTE;
}

void NOSImageFile::moveSymbolNext(DataRefImpl &Symb) const {
  Symb = toNOSRef(fromNOSRef(Symb) + 1);
}

Expected<uint32_t> NOSImageFile::getSymbolFlags(DataRefImpl Symb) const {
  const NOSImageSymbol &S = getImageSymbol(Symb);
  switch (S.Kind) {
  case NOSImageSymbol::Export:
    return SymbolRef::SF_Global | SymbolRef::SF_Exported |
           (S.Section != NOS_NO_INDEX &&
                    isSectionExecutable(toNOSRef(S.Section))
                ? SymbolRef::SF_Executable
                : SymbolRef::SF_None);
  case NOSImageSymbol::Path:
    return SymbolRef::SF_Executable;
  case NOSImageSymbol::Import:
    return SymbolRef::SF_Global | SymbolRef::SF_Undefined;
  }
  llvm_unreachable("NOSImageSymbol の種類");
}

basic_symbol_iterator NOSImageFile::symbol_begin() const {
  return basic_symbol_iterator(SymbolRef(toNOSRef(0), this));
}

basic_symbol_iterator NOSImageFile::symbol_end() const {
  return basic_symbol_iterator(SymbolRef(toNOSRef(Symbols.size()), this));
}

Expected<StringRef> NOSImageFile::getSymbolName(DataRefImpl Symb) const {
  const NOSImageSymbol &S = getImageSymbol(Symb);
  if (S.Kind == NOSImageSymbol::Import)
    return File.key(&table<nos_import>(NOS_TABLE_IMPORTS)[S.Entry]).Name;
  return File.key(&File.table<nos_export>(NOS_TABLE_EXPORTS)[S.Entry]).Name;
}

Expected<SymbolRef::Type> NOSImageFile::getSymbolType(DataRefImpl Symb) const {
  const NOSImageSymbol &S = getImageSymbol(Symb);
  if (S.Kind == NOSImageSymbol::Path)
    return SymbolRef::ST_Function;
  StringRef Shape = getSymbolShape(Symb);
  if (!Shape.empty())
    return *reinterpret_cast<const uint64_t *>(Shape.data()) == NOS_SHAPE_FN
               ? SymbolRef::ST_Function
               : SymbolRef::ST_Data;
  // 形の無い印（アセンブリーの宣言）は、置き場の領域から決める
  if (S.Section == NOS_NO_INDEX)
    return SymbolRef::ST_Unknown;
  return isSectionExecutable(toNOSRef(S.Section)) ? SymbolRef::ST_Function
                                                  : SymbolRef::ST_Data;
}

Expected<section_iterator>
NOSImageFile::getSymbolSection(DataRefImpl Symb) const {
  const NOSImageSymbol &S = getImageSymbol(Symb);
  if (S.Section == NOS_NO_INDEX)
    return section_end();
  return section_iterator(SectionRef(toNOSRef(S.Section), this));
}

void NOSImageFile::moveSectionNext(DataRefImpl &Sec) const {
  Sec = toNOSRef(fromNOSRef(Sec) + 1);
}

Expected<StringRef> NOSImageFile::getSectionName(DataRefImpl Sec) const {
  return StringRef(nos_rule_region(getRegion(Sec).kind)->name);
}

Expected<ArrayRef<uint8_t>>
NOSImageFile::getSectionContents(DataRefImpl Sec) const {
  const nos_region &G = getRegion(Sec);
  if (!(nos_rule_region(G.kind)->flags & NOS_REGION_RULE_CONTENT))
    return ArrayRef<uint8_t>();
  return File.bytes(G.offset, G.bytes);
}

bool NOSImageFile::isSectionText(DataRefImpl Sec) const {
  return isSectionExecutable(Sec);
}

bool NOSImageFile::isSectionData(DataRefImpl Sec) const {
  return !isSectionVirtual(Sec) && !isSectionExecutable(Sec);
}

bool NOSImageFile::isSectionBSS(DataRefImpl Sec) const {
  return isSectionVirtual(Sec);
}

bool NOSImageFile::isSectionVirtual(DataRefImpl Sec) const {
  return !(nos_rule_region(getRegion(Sec).kind)->flags &
           NOS_REGION_RULE_CONTENT);
}

relocation_iterator NOSImageFile::section_rel_begin(DataRefImpl Sec) const {
  return relocation_iterator(RelocationRef(toNOSRef(0), this));
}

relocation_iterator NOSImageFile::section_rel_end(DataRefImpl Sec) const {
  return relocation_iterator(RelocationRef(toNOSRef(0), this));
}

section_iterator NOSImageFile::section_begin() const {
  return section_iterator(SectionRef(toNOSRef(0), this));
}

section_iterator NOSImageFile::section_end() const {
  return section_iterator(SectionRef(toNOSRef(Regions.size()), this));
}

void NOSImageFile::moveRelocationNext(DataRefImpl &Rel) const {
  llvm_unreachable("イメージは書き換えの項を持たない");
}

uint64_t NOSImageFile::getRelocationOffset(DataRefImpl Rel) const {
  llvm_unreachable("イメージは書き換えの項を持たない");
}

symbol_iterator NOSImageFile::getRelocationSymbol(DataRefImpl Rel) const {
  llvm_unreachable("イメージは書き換えの項を持たない");
}

uint64_t NOSImageFile::getRelocationType(DataRefImpl Rel) const {
  llvm_unreachable("イメージは書き換えの項を持たない");
}

void NOSImageFile::getRelocationTypeName(DataRefImpl Rel,
                                         SmallVectorImpl<char> &Result) const {
  llvm_unreachable("イメージは書き換えの項を持たない");
}
