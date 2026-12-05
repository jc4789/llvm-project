//===- NOS.cpp - Nocturne .NOS files --------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/Object/NOS.h"
#include "llvm/Object/Error.h"
#include <cstring>

using namespace llvm;
using namespace llvm::object;

Expected<NOSFile> NOSFile::read(MemoryBufferRef Buffer) {
  NOSFile Result;
  const char *Start = Buffer.getBufferStart();
  if (reinterpret_cast<uintptr_t>(Start) % 8 != 0) {
    // 読み手は 8 byte に揃った記憶だけを読む（docs/nos.md の 9 章）。WritableMemoryBuffer は 16 に揃う。
    std::unique_ptr<WritableMemoryBuffer> Aligned =
        WritableMemoryBuffer::getNewUninitMemBuffer(Buffer.getBufferSize(),
                                                    Buffer.getBufferIdentifier());
    if (!Aligned)
      return createStringError(object_error::parse_failed,
                               "%s：揃った写しの記憶を確保できない",
                               Buffer.getBufferIdentifier().str().c_str());
    std::memcpy(Aligned->getBufferStart(), Start, Buffer.getBufferSize());
    Start = Aligned->getBufferStart();
    Result.Copy = std::move(Aligned);
  }
  nos_fault Fault = nos_read(Start, Buffer.getBufferSize(), &Result.F);
  if (Fault.status != NOS_OK)
    return createStringError(object_error::parse_failed, "%s：%s",
                             Buffer.getBufferIdentifier().str().c_str(),
                             describeNOSFault(Fault).c_str());
  return std::move(Result);
}

NOSFile NOSFile::view(const void *Image) {
  NOSFile Result;
  nos_view(Image, &Result.F);
  return Result;
}

bool NOSFile::isImage() const {
  const nos_file_rule *Rule = nos_rule_file(kind());
  return Rule && (Rule->flags & NOS_FILE_RULE_IMAGE);
}

std::vector<StringRef> NOSFile::names(uint64_t First, uint64_t Count) const {
  std::vector<StringRef> Result;
  Result.reserve(Count);
  NOSSpan<nos_name> Names(F.names);
  for (uint64_t I = First; I < First + Count; ++I)
    Result.push_back(text(Names[I].name, Names[I].name_bytes));
  return Result;
}

ArrayRef<uint8_t> NOSFile::tableBytes(uint64_t Kind,
                                      uint64_t Architecture) const {
  nos_span S = nos_span_get(&F, Kind, Architecture);
  return {S.at, S.count * S.stride};
}

NOSSpan<nos_relocation> NOSFile::chunkRelocations(const nos_chunk &C) const {
  nos_span All = nos_span_get(&F, NOS_TABLE_RELOCATIONS, NOS_NO_INDEX);
  nos_span S = {All.at + C.reloc_first * All.stride, C.reloc_count, All.stride};
  return NOSSpan<nos_relocation>(S);
}

template <typename Rule>
static std::string ruleName(const Rule *R, uint64_t Kind) {
  return R ? std::string(R->name) : std::to_string(Kind);
}

std::string llvm::object::getNOSKindName(uint64_t Kind) {
  return ruleName(nos_rule_file(Kind), Kind);
}
std::string llvm::object::getNOSTableKindName(uint64_t Kind) {
  return ruleName(nos_rule_table(Kind), Kind);
}
std::string llvm::object::getNOSRegionKindName(uint64_t Kind) {
  return ruleName(nos_rule_region(Kind), Kind);
}
std::string llvm::object::getNOSChunkKindName(uint64_t Kind) {
  return ruleName(nos_rule_chunk(Kind), Kind);
}
std::string llvm::object::getNOSRelocationKindName(uint64_t Kind) {
  return ruleName(nos_rule_reloc(Kind), Kind);
}

std::string llvm::object::describeNOSFault(const nos_fault &Fault) {
  std::string Where =
      Fault.table == 0 ? std::string("頭")
                       : "表 " + getNOSTableKindName(Fault.table);
  if (Fault.architecture != NOS_NO_INDEX)
    Where += "（アーキテクチャー " + std::to_string(Fault.architecture) + "）";
  if (Fault.entry != NOS_NO_INDEX)
    Where += " の項 " + std::to_string(Fault.entry);
  return Where + "：" + nos_status_text(Fault.status);
}

namespace {
// アーキテクチャーの名前（docs/nos.md の 3.11。x86-64 は docs/nocturne-native-abi.md の §0）と LLVM のアーキテクチャー、
// 巻き戻しの記録の保たれるレジスターの語の並び（docs/nos.md の 3.8。x86-64 は §0 の「巻き戻し」）。アーキテクチャーを足す
// 時は、項を足す。
constexpr StringLiteral X86_64Saved[] = {"rbx", "rbp", "r12",
                                         "r13", "r14", "r15"};

struct NOSArchitecture {
  StringRef Name;
  Triple::ArchType Type;
  ArrayRef<StringLiteral> Saved;
};
constexpr NOSArchitecture NOSArchitectures[] = {
    {"x86-64", Triple::x86_64, X86_64Saved},
};
} // namespace

Triple::ArchType llvm::object::getNOSArchitectureType(StringRef Name) {
  for (const NOSArchitecture &A : NOSArchitectures)
    if (A.Name == Name)
      return A.Type;
  return Triple::UnknownArch;
}

StringRef llvm::object::getNOSArchitectureName(Triple::ArchType Arch) {
  for (const NOSArchitecture &A : NOSArchitectures)
    if (A.Type == Arch)
      return A.Name;
  return {};
}

SmallVector<StringRef> llvm::object::getNOSArchitectureNames() {
  SmallVector<StringRef> Names;
  for (const NOSArchitecture &A : NOSArchitectures)
    Names.push_back(A.Name);
  return Names;
}

ArrayRef<StringLiteral> llvm::object::getNOSUnwindSavedNames(StringRef Name) {
  for (const NOSArchitecture &A : NOSArchitectures)
    if (A.Name == Name)
      return A.Saved;
  return {};
}
