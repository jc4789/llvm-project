//===---- llvm-jitlink-nos.cpp -- .NOS parsing support for llvm-jitlink ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOBJ のグラフ（jitlink::createLinkGraphFromNOSObject）の、-check と -show-addrs のための記録。
//
//===----------------------------------------------------------------------===//

#include "llvm-jitlink.h"

#include "llvm/ExecutionEngine/JITLink/NOS.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/Path.h"

#define DEBUG_TYPE "llvm_jitlink"

using namespace llvm;
using namespace llvm::jitlink;

/// 語（インポートの語と道の語）の書き換えの相手。
static Expected<Symbol &> getNOSWordTarget(LinkGraph &G, Block &B) {
  auto E = llvm::find_if(B.edges(), [](Edge &E) { return E.isRelocation(); });
  if (E == B.edges().end())
    return make_error<StringError>(Twine(G.getName()) +
                                       "：語が書き換えの項を持たない",
                                   inconvertibleErrorCode());
  return E->getTarget();
}

namespace llvm {

Error registerNOSGraphInfo(Session &S, LinkGraph &G) {
  std::lock_guard<std::mutex> Lock(S.M);

  StringRef FileName = sys::path::filename(G.getName());
  auto [It, Inserted] = S.FileInfos.try_emplace(FileName);
  if (!Inserted)
    return make_error<StringError>(
        Twine("-check では、ファイルの名前が重ならない（重なり：\"") +
            FileName + "\"）",
        inconvertibleErrorCode());
  Session::FileInfo &FileInfo = It->second;

  for (Symbol *Sym : G.absolute_symbols())
    S.SymbolInfos[Sym->getName()] = {Sym->getSize(),
                                     Sym->getAddress().getValue()};

  for (Section &Sec : G.sections()) {
    // スレッドごとのデータのテンプレート（NoAlloc）は、実行側の記憶に無い。
    if (Sec.getMemLifetime() == orc::MemLifetime::NoAlloc ||
        Sec.blocks().empty())
      continue;

    bool Words = Sec.getName() == NOSWordsSectionName;
    for (Symbol *Sym : Sec.symbols()) {
      if (Words)
        if (Error Err = FileInfo.registerGOTEntry(G, *Sym, getNOSWordTarget))
          return Err;
      if (!Sym->hasName())
        continue;
      if (Sym->isSymbolZeroFill())
        S.SymbolInfos[Sym->getName()] = {Sym->getSize(),
                                         Sym->getAddress().getValue()};
      else
        S.SymbolInfos[Sym->getName()] = {Sym->getSymbolContent(),
                                         Sym->getAddress().getValue(),
                                         Sym->getTargetFlags()};
    }

    // ブロックは、同じセクションの中で一続きの作業の記憶に並ぶ（BasicLayout）。
    SectionRange Range(Sec);
    Block &First = *Range.getFirstBlock();
    bool ZeroFill = First.isZeroFill();
    if (llvm::any_of(Sec.blocks(),
                     [&](Block *B) { return B->isZeroFill() != ZeroFill; }))
      return make_error<StringError>(Twine(G.getName()) + "：セクション " +
                                         Sec.getName() +
                                         " が 0 の塊と中身の塊を併せ持つ",
                                     inconvertibleErrorCode());
    if (ZeroFill)
      FileInfo.SectionInfos[Sec.getName()] = {Range.getSize(),
                                              Range.getStart().getValue()};
    else
      FileInfo.SectionInfos[Sec.getName()] = {
          ArrayRef<char>(First.getContent().data(), Range.getSize()),
          Range.getStart().getValue(), 0};
  }

  return Error::success();
}

} // end namespace llvm
