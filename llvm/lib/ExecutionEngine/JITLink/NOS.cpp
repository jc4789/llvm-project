//===----------- NOS.cpp - Generic JIT link functions for .NOS ------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/ExecutionEngine/JITLink/NOS.h"
#include "NOSLinkGraphBuilder.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/Support/Endian.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>

#define DEBUG_TYPE "jitlink"

using namespace llvm;
using namespace llvm::jitlink;
using support::endian::read64le;
using support::endian::write64le;

namespace {

/// 区切りの byte。厳密な UTF-8（RFC 3629）は 0xFF を含まない。
constexpr char ImportSeparator = '\xFF';

/// JIT が結ぶアーキテクチャー（docs/nos.md の 3.11 の名前から Triple::ArchType へは object::getNOSArchitectureType）。
const NOSArchitecture *const Architectures[] = {&NOSArchitecture_x86_64};

const NOSArchitecture *architectureOf(Triple::ArchType Arch) {
  for (const NOSArchitecture *A : Architectures)
    if (A->Arch == Arch)
      return A;
  return nullptr;
}

/// 項ごとに一つのブロックのセクションを、一続きの表として引く。並べ方（BasicLayout）は同じセクションのブロックを
/// 続けて置き、項の大きさは 8 の倍数で揃えは 8 なので、隙間は無い。
Expected<NOSCodeTable> tableOf(LinkGraph &G, StringRef SectionName) {
  NOSCodeTable T;
  Section *S = G.findSectionByName(SectionName);
  if (!S || S->blocks().empty())
    return T;
  SectionRange Range(*S);
  T.EntryBytes = Range.getFirstBlock()->getSize();
  uint64_t Count = 0;
  for (Block *B : S->blocks()) {
    if (B->getSize() != T.EntryBytes)
      return make_error<JITLinkError>(Twine(G.getName()) + "：表 " + SectionName +
                                      " の項の大きさが揃わない");
    ++Count;
  }
  if (Range.getSize() != Count * T.EntryBytes)
    return make_error<JITLinkError>(Twine(G.getName()) + "：表 " + SectionName +
                                    " の項が一続きに並ばない");
  T.Range = Range.getRange();
  return T;
}

/// 確保の後：unwind の項の frame_desc に、項が KeepAlive の辺で指す戻し方の、unwind_descs の中の添字を書く。
Error writeUnwindFrames(LinkGraph &G) {
  Section *Rows = G.findSectionByName(NOSUnwindSectionName);
  if (!Rows)
    return Error::success();
  Expected<NOSCodeTable> Descs = tableOf(G, NOSUnwindDescsSectionName);
  if (!Descs)
    return Descs.takeError();
  for (Block *Row : Rows->blocks()) {
    auto Desc = llvm::find_if(Row->edges(), [](const Edge &E) {
      return E.getKind() == Edge::KeepAlive;
    });
    if (Desc == Row->edges().end())
      return make_error<JITLinkError>(Twine(G.getName()) +
                                      "：巻き戻しの項が戻し方を指さない");
    uint64_t Index = (Desc->getTarget().getAddress() - Descs->Range.Start) /
                     Descs->EntryBytes;
    write64le(Row->getAlreadyMutableContent().data() +
                  offsetof(nos_unwind, frame_desc),
              Index);
  }
  return Error::success();
}

/// 書き換えの後：unwind の項を start の昇順に並べ、長さ 0 の項と重なる項を断る（docs/nos.md の 3.8 の UNWIND と同じ
/// 決まり）。
Error sortUnwindTable(LinkGraph &G) {
  Section *Rows = G.findSectionByName(NOSUnwindSectionName);
  if (!Rows || Rows->blocks().empty())
    return Error::success();
  using Row = std::array<uint64_t, sizeof(nos_unwind) / sizeof(uint64_t)>;
  SmallVector<Block *, 16> Blocks(Rows->blocks().begin(),
                                  Rows->blocks().end());
  llvm::sort(Blocks, [](const Block *A, const Block *B) {
    return A->getAddress() < B->getAddress();
  });
  SmallVector<Row, 16> Values;
  for (Block *B : Blocks) {
    Row V;
    for (size_t W = 0; W < V.size(); ++W)
      V[W] = read64le(B->getContent().data() + W * sizeof(uint64_t));
    Values.push_back(V);
  }
  constexpr size_t Start = offsetof(nos_unwind, start) / sizeof(uint64_t);
  constexpr size_t Length = offsetof(nos_unwind, length) / sizeof(uint64_t);
  llvm::sort(Values,
             [](const Row &A, const Row &B) { return A[Start] < B[Start]; });
  for (size_t I = 0; I < Values.size(); ++I) {
    if (Values[I][Length] == 0 ||
        (I > 0 && Values[I][Start] - Values[I - 1][Start] <
                      Values[I - 1][Length]))
      return make_error<JITLinkError>(
          Twine(G.getName()) + "：巻き戻しの記録の範囲が重なる（位置 " +
          Twine(Values[I][Start]) + "）");
    for (size_t W = 0; W < Values[I].size(); ++W)
      write64le(Blocks[I]->getAlreadyMutableContent().data() +
                    W * sizeof(uint64_t),
                Values[I][W]);
  }
  return Error::success();
}

} // namespace

namespace llvm {
namespace jitlink {

std::string getNOSImportName(StringRef Library, StringRef Name,
                             StringRef Shape) {
  std::string Result;
  Result.reserve(3 + Library.size() + Name.size() + Shape.size());
  Result += ImportSeparator;
  Result += Library;
  Result += ImportSeparator;
  Result += Name;
  Result += ImportSeparator;
  Result += Shape;
  return Result;
}

std::optional<NOSImportName> parseNOSImportName(StringRef Name) {
  if (!Name.consume_front(StringRef(&ImportSeparator, 1)))
    return std::nullopt;
  auto [Library, Rest] = Name.split(ImportSeparator);
  auto [Symbol, Shape] = Rest.split(ImportSeparator);
  if (Library.empty() || Symbol.empty() || Rest.size() == Symbol.size() ||
      Shape.size() % sizeof(uint64_t))
    return std::nullopt;
  return NOSImportName{Library, Symbol, Shape};
}

orc::ExecutorAddr getNOSGraphBase(LinkGraph &G) {
  std::optional<orc::ExecutorAddr> Base;
  for (Section &S : G.sections()) {
    if (S.getMemLifetime() == orc::MemLifetime::NoAlloc)
      continue;
    for (Block *B : S.blocks())
      if (!Base || B->getAddress() < *Base)
        Base = B->getAddress();
  }
  return Base.value_or(orc::ExecutorAddr());
}

Expected<NOSCodeTables> getNOSCodeTables(LinkGraph &G) {
  NOSCodeTables Tables;
  Expected<NOSCodeTable> Unwind = tableOf(G, NOSUnwindSectionName);
  if (!Unwind)
    return Unwind.takeError();
  Expected<NOSCodeTable> Descs = tableOf(G, NOSUnwindDescsSectionName);
  if (!Descs)
    return Descs.takeError();
  Tables.Unwind = *Unwind;
  Tables.UnwindDescs = *Descs;
  return Tables;
}

void addNOSPasses(PassConfiguration &Config) {
  Config.PostAllocationPasses.push_back(writeUnwindFrames);
  Config.PostFixupPasses.push_back(sortUnwindTable);
}

Expected<std::unique_ptr<LinkGraph>>
createLinkGraphFromNOSObject(MemoryBufferRef ObjectBuffer,
                             std::shared_ptr<orc::SymbolStringPool> SSP) {
  Expected<object::NOSFile> File = object::NOSFile::read(ObjectBuffer);
  if (!File)
    return File.takeError();
  if (!File->isObject())
    return make_error<JITLinkError>(ObjectBuffer.getBufferIdentifier() +
                                    "：オブジェクト（.NOBJ）でない");
  // オブジェクトはアーキテクチャーを一つ持つ（docs/nos.md の 5 章）。
  StringRef Name = File->architectureName(0);
  const NOSArchitecture *Arch =
      architectureOf(object::getNOSArchitectureType(Name));
  if (!Arch)
    return make_error<JITLinkError>(ObjectBuffer.getBufferIdentifier() +
                                    "：アーキテクチャー " + Name +
                                    " を JIT は結ばない");
  return buildNOSLinkGraph(*File, ObjectBuffer, std::move(SSP), *Arch);
}

void link_NOS(std::unique_ptr<LinkGraph> G,
              std::unique_ptr<JITLinkContext> Ctx) {
  const NOSArchitecture *Arch = architectureOf(G->getTargetTriple().getArch());
  if (!Arch)
    return Ctx->notifyFailed(make_error<JITLinkError>(
        Twine(G->getName()) + "：アーキテクチャー " +
        G->getTargetTriple().getArchName() + " を JIT は結ばない"));
  Arch->Link(std::move(G), std::move(Ctx));
}

} // end namespace jitlink
} // end namespace llvm
