//===- NOSObjectFile.cpp - Nocturne .NOBJ objects -------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOBJ（docs/nos.md の 5 章）と、.NOS の ObjectFile に共通の部分。ファイルは NOSFile（common/nos_read.h の nos_read）が
// 確かめた物で、ここは確かめた表を ObjectFile の口に写すだけである。
//
//===----------------------------------------------------------------------===//

#include "llvm/Object/Error.h"
#include "llvm/Object/NOS.h"
#include "llvm/TargetParser/SubtargetFeature.h"

using namespace llvm;
using namespace llvm::object;

NOSObjectFileBase::NOSObjectFileBase(unsigned int Type, MemoryBufferRef Source,
                                     NOSFile File, uint64_t Architecture)
    : ObjectFile(Type, Source), File(std::move(File)),
      Architecture(Architecture) {
  FormatName = "nos-" + StringRef(getNOSKindName(this->File.kind())).lower() +
               "-" + getArchitectureName().str();
}

std::vector<StringRef> NOSObjectFileBase::getRequiredFeatures() const {
  const nos_architecture &A = getNOSArchitecture();
  return File.names(A.feature_first, A.feature_count);
}

Triple::ArchType NOSObjectFileBase::getArch() const {
  return getNOSArchitectureType(getArchitectureName());
}

// .NOS の機能の名前は、CPU の作り手が CPUID の欄に付けた名前（docs/nocturne-native-abi.md の §0）で、LLVM の subtarget の
// 機能の名前ではない。命令と名前の対応はターゲットが持ち、Object は持たない。要る機能は getRequiredFeatures で引く。
Expected<SubtargetFeatures> NOSObjectFileBase::getFeatures() const {
  return SubtargetFeatures();
}

Expected<uint64_t> NOSObjectFileBase::getStartAddress() const {
  const nos_file_rule *Rule = nos_rule_file(File.kind());
  if (!(Rule->flags & NOS_FILE_RULE_ENTRY))
    return createStringError(object_error::parse_failed,
                             "%s：%s のファイルは入口を持たない",
                             getFileName().str().c_str(), Rule->name);
  return getNOSArchitecture().entry;
}

//===----------------------------------------------------------------------===//
// .NOBJ
//===----------------------------------------------------------------------===//

Expected<std::unique_ptr<NOSObjectFile>>
NOSObjectFile::create(MemoryBufferRef Source) {
  Expected<NOSFile> File = NOSFile::read(Source);
  if (!File)
    return File.takeError();
  if (!File->isObject())
    return createStringError(object_error::invalid_file_type,
                             "%s：%s のファイルで、オブジェクト（.NOBJ）でない",
                             Source.getBufferIdentifier().str().c_str(),
                             getNOSKindName(File->kind()).c_str());
  return std::unique_ptr<NOSObjectFile>(
      new NOSObjectFile(Source, std::move(*File)));
}

NOSObjectFile::NOSObjectFile(MemoryBufferRef Source, NOSFile F)
    : NOSObjectFileBase(ID_NOSObject, Source, std::move(F), 0) {
  NOSSpan<nos_chunk> Chunks = getChunks();
  ChunkNames.reserve(Chunks.size());
  for (const nos_chunk &C : Chunks) {
    std::string Name = getNOSChunkKindName(C.kind);
    if (C.table != 0)
      Name += ":" + getNOSTableKindName(C.table);
    if (C.name_bytes != 0)
      Name += ":" + File.text(C.name, C.name_bytes).str();
    ChunkNames.push_back(std::move(Name));
  }
}

StringRef NOSObjectFile::getImportLibrary(const nos_symbol &Symbol) const {
  if (Symbol.import_index == NOS_NO_INDEX)
    return {};
  const nos_obj_import &I = getObjectImports()[Symbol.import_index];
  return File.text(I.library, I.library_bytes);
}

StringRef NOSObjectFile::getSymbolShape(DataRefImpl Symb) const {
  return File.key(&getNOSSymbol(Symb)).Shape;
}

// 塊の中身がリンクの後に置かれる領域の種類（docs/nos.md の 3.2、5.1）。保護はその領域の種類の決まりから引く。スレッドごとの
// データの区画は書ける。ATTACHED はマップしない。
static const nos_region_rule *chunkRegion(uint64_t ChunkKind) {
  static constexpr struct {
    uint64_t Chunk, Region;
  } Placement[] = {
      {NOS_CHUNK_CODE, NOS_REGION_CODE},
      {NOS_CHUNK_CONSTANT, NOS_REGION_CONSTANT},
      {NOS_CHUNK_DATA, NOS_REGION_DATA},
      {NOS_CHUNK_ZERO, NOS_REGION_ZERO},
      {NOS_CHUNK_THREAD_DATA, NOS_REGION_DATA},
      {NOS_CHUNK_THREAD_ZERO, NOS_REGION_ZERO},
      {NOS_CHUNK_UNWIND, NOS_REGION_CONSTANT},
  };
  for (const auto &P : Placement)
    if (P.Chunk == ChunkKind)
      return nos_rule_region(P.Region);
  return nullptr;
}

bool NOSObjectFile::isSectionWritable(DataRefImpl Sec) const {
  const nos_region_rule *R = chunkRegion(getChunk(Sec).kind);
  return R && (R->flags & NOS_REGION_RULE_WRITE);
}

bool NOSObjectFile::isSectionExecutable(DataRefImpl Sec) const {
  const nos_region_rule *R = chunkRegion(getChunk(Sec).kind);
  return R && (R->flags & NOS_REGION_RULE_EXECUTE);
}

void NOSObjectFile::moveSymbolNext(DataRefImpl &Symb) const {
  Symb = toNOSRef(fromNOSRef(Symb) + 1);
}

Expected<uint32_t> NOSObjectFile::getSymbolFlags(DataRefImpl Symb) const {
  const nos_symbol &S = getNOSSymbol(Symb);
  uint32_t Flags = SymbolRef::SF_None;
  if (S.chunk == NOS_NO_INDEX)
    Flags |= SymbolRef::SF_Undefined;
  if (S.scope == NOS_SCOPE_IMAGE)
    Flags |= SymbolRef::SF_Global;
  if (S.flags & NOS_SYM_EXPORT)
    Flags |= SymbolRef::SF_Exported;
  if (S.chunk != NOS_NO_INDEX && isSectionExecutable(toNOSRef(S.chunk)))
    Flags |= SymbolRef::SF_Executable;
  return Flags;
}

basic_symbol_iterator NOSObjectFile::symbol_begin() const {
  return basic_symbol_iterator(SymbolRef(toNOSRef(0), this));
}

basic_symbol_iterator NOSObjectFile::symbol_end() const {
  return basic_symbol_iterator(
      SymbolRef(toNOSRef(getNOSSymbols().size()), this));
}

Expected<StringRef> NOSObjectFile::getSymbolName(DataRefImpl Symb) const {
  return File.key(&getNOSSymbol(Symb)).Name;
}

Expected<uint64_t> NOSObjectFile::getSymbolAddress(DataRefImpl Symb) const {
  return getSymbolValueImpl(Symb);
}

uint64_t NOSObjectFile::getSymbolValueImpl(DataRefImpl Symb) const {
  const nos_symbol &S = getNOSSymbol(Symb);
  return S.chunk == NOS_NO_INDEX ? 0 : S.offset;
}

Expected<SymbolRef::Type> NOSObjectFile::getSymbolType(DataRefImpl Symb) const {
  return (getNOSSymbol(Symb).flags & NOS_SYM_FUNCTION) ? SymbolRef::ST_Function
                                                       : SymbolRef::ST_Data;
}

Expected<section_iterator>
NOSObjectFile::getSymbolSection(DataRefImpl Symb) const {
  const nos_symbol &S = getNOSSymbol(Symb);
  if (S.chunk == NOS_NO_INDEX)
    return section_end();
  return section_iterator(SectionRef(toNOSRef(S.chunk), this));
}

void NOSObjectFile::moveSectionNext(DataRefImpl &Sec) const {
  Sec = toNOSRef(fromNOSRef(Sec) + 1);
}

Expected<StringRef> NOSObjectFile::getSectionName(DataRefImpl Sec) const {
  return StringRef(ChunkNames[fromNOSRef(Sec)]);
}

Expected<ArrayRef<uint8_t>>
NOSObjectFile::getSectionContents(DataRefImpl Sec) const {
  const nos_chunk &C = getChunk(Sec);
  if (!(nos_rule_chunk(C.kind)->flags & NOS_CHUNK_RULE_CONTENT))
    return ArrayRef<uint8_t>();
  return File.chunkData(C);
}

bool NOSObjectFile::isSectionText(DataRefImpl Sec) const {
  return nos_rule_chunk(getChunk(Sec).kind)->flags & NOS_CHUNK_RULE_CODE;
}

bool NOSObjectFile::isSectionData(DataRefImpl Sec) const {
  uint64_t Flags = nos_rule_chunk(getChunk(Sec).kind)->flags;
  return (Flags & NOS_CHUNK_RULE_CONTENT) && !(Flags & NOS_CHUNK_RULE_CODE);
}

bool NOSObjectFile::isSectionBSS(DataRefImpl Sec) const {
  return !(nos_rule_chunk(getChunk(Sec).kind)->flags & NOS_CHUNK_RULE_CONTENT);
}

bool NOSObjectFile::isSectionVirtual(DataRefImpl Sec) const {
  return isSectionBSS(Sec);
}

relocation_iterator NOSObjectFile::section_rel_begin(DataRefImpl Sec) const {
  return relocation_iterator(
      RelocationRef(toNOSRef(getChunk(Sec).reloc_first), this));
}

relocation_iterator NOSObjectFile::section_rel_end(DataRefImpl Sec) const {
  const nos_chunk &C = getChunk(Sec);
  return relocation_iterator(
      RelocationRef(toNOSRef(C.reloc_first + C.reloc_count), this));
}

section_iterator NOSObjectFile::section_begin() const {
  return section_iterator(SectionRef(toNOSRef(0), this));
}

section_iterator NOSObjectFile::section_end() const {
  return section_iterator(SectionRef(toNOSRef(getChunks().size()), this));
}

void NOSObjectFile::moveRelocationNext(DataRefImpl &Rel) const {
  Rel = toNOSRef(fromNOSRef(Rel) + 1);
}

symbol_iterator NOSObjectFile::getRelocationSymbol(DataRefImpl Rel) const {
  const nos_relocation &R = getNOSRelocation(Rel);
  if (nos_rule_reloc(R.kind)->flags & NOS_RELOC_RULE_NO_SYMBOL)
    return symbol_end();
  return symbol_iterator(SymbolRef(toNOSRef(R.symbol), this));
}

void NOSObjectFile::getRelocationTypeName(DataRefImpl Rel,
                                          SmallVectorImpl<char> &Result) const {
  StringRef Name = nos_rule_reloc(getNOSRelocation(Rel).kind)->name;
  Result.append(Name.begin(), Name.end());
}
