//===- NOSLinkGraphBuilder.cpp - .NOS LinkGraph builder -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "NOSLinkGraphBuilder.h"
#include "DefineExternalSectionStartAndEndSymbols.h"

#include "llvm/ADT/MapVector.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ExecutionEngine/JITLink/NOS.h"
#include "llvm/MC/MCSectionNOS.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/MathExtras.h"
#include <algorithm>

#define DEBUG_TYPE "jitlink"

using namespace llvm;
using namespace llvm::jitlink;

static constexpr StringRef InitPrefix = ".init_array";
static constexpr StringRef FiniPrefix = ".fini_array";
static constexpr StringRef DwarfPrefix = ".debug_";

std::optional<NOSStructorSection>
jitlink::getNOSStructorSection(StringRef Name) {
  NOSStructorSection S;
  if (Name.consume_front(InitPrefix))
    S.IsFini = false;
  else if (Name.consume_front(FiniPrefix))
    S.IsFini = true;
  else
    return std::nullopt;
  if (Name.empty()) {
    S.Priority = NOS_PRIORITY_DEFAULT;
    return S;
  }
  if (!Name.consume_front(".") || Name.getAsInteger(10, S.Priority) ||
      S.Priority == NOS_PRIORITY_DEFAULT)
    return std::nullopt;
  return S;
}

static std::string structorSectionName(StringRef Prefix, uint32_t Priority) {
  if (Priority == NOS_PRIORITY_DEFAULT)
    return Prefix.str();
  return (Prefix + "." + Twine(Priority)).str();
}

/// 役割から決まるグラフのセクションの名前か。
static bool isRoleSectionName(StringRef Name) {
  if (Name == NOSUnwindSectionName || Name == NOSTLSTemplateSectionName ||
      Name == NOSTLSDescriptorSectionName || getNOSStructorSection(Name))
    return true;
  return Name.consume_front(DwarfPrefix) && NOS::dwarfPartFromName(Name);
}

/// ファイルのセクションの名前のグラフのセクションに入る役割。
static bool isFileNamedRole(uint32_t Role) {
  return Role == NOS_ROLE_CODE || Role == NOS_ROLE_CONSTANT ||
         Role == NOS_ROLE_DATA || Role == NOS_ROLE_ZERO;
}

namespace {
/// セクションが入るグラフのセクション。
struct Place {
  std::string Name;
  orc::MemProt Prot;
  bool NoAlloc = false;
};
} // namespace

/// TLS ブロックのテンプレートに入るセクションか。
static bool isTLSRole(uint32_t Role) {
  return Role == NOS_ROLE_TLS_DATA || Role == NOS_ROLE_TLS_ZERO;
}

/// マップしないセクションと TLS のセクション（TLS ブロックのテンプレートに入る）
/// は空。
static std::optional<Place> placeOf(const nos_section &C, StringRef Name) {
  using orc::MemProt;
  switch (static_cast<nos_role>(C.role)) {
  case NOS_ROLE_CODE:
    return Place{Name.str(), MemProt::Read | MemProt::Exec};
  case NOS_ROLE_CONSTANT:
    return Place{Name.str(), MemProt::Read};
  case NOS_ROLE_DATA:
  case NOS_ROLE_ZERO:
    return Place{Name.str(), MemProt::Read | MemProt::Write};
  case NOS_ROLE_TLS_DATA:
  case NOS_ROLE_TLS_ZERO:
    return std::nullopt;
  case NOS_ROLE_INIT:
    return Place{structorSectionName(InitPrefix, C.priority), MemProt::Read};
  case NOS_ROLE_FINI:
    return Place{structorSectionName(FiniPrefix, C.priority), MemProt::Read};
  case NOS_ROLE_UNWIND:
    return Place{NOSUnwindSectionName.str(), MemProt::Read};
  case NOS_ROLE_DEBUG:
    return Place{(DwarfPrefix + NOS::dwarfPartName(C.dwarf_part)).str(),
                 MemProt::Read, true};
  case NOS_ROLE_DECLARATION:
  case NOS_ROLE_BLOB:
  case NOS_ROLE_STACK_SIZES:
    return std::nullopt;
  }
  llvm_unreachable("読み込みが拒否した役割");
}

static bool isZeroRole(uint32_t Role) { return Role == NOS_ROLE_ZERO; }

/// 同じ名前のグラフのセクションに並べられる役割か（名前付きの配列は、DATA と
/// ZERO を並べられる）。
static bool canShareGraphSection(uint32_t A, uint32_t B) {
  auto IsData = [](uint32_t Role) {
    return Role == NOS_ROLE_DATA || Role == NOS_ROLE_ZERO;
  };
  return A == B || (IsData(A) && IsData(B));
}

NOSLinkGraphBuilder::~NOSLinkGraphBuilder() = default;

NOSLinkGraphBuilder::NOSLinkGraphBuilder(
    const object::NOSObjectFile &Obj,
    std::shared_ptr<orc::SymbolStringPool> SSP, Triple TT,
    SubtargetFeatures Features,
    LinkGraph::GetEdgeKindNameFunction GetEdgeKindName)
    : Obj(Obj), G(std::make_unique<LinkGraph>(
                    Obj.getFileName().str(), std::move(SSP), std::move(TT),
                    std::move(Features), GetEdgeKindName)) {}

Expected<std::unique_ptr<LinkGraph>> NOSLinkGraphBuilder::buildGraph() {
  LLVM_DEBUG(dbgs() << "Building jitlink graph for .NOS object "
                    << G->getName() << "\n");
  discardDuplicateGroups();
  if (Error E = graphifySections())
    return std::move(E);
  if (Error E = graphifySymbols())
    return std::move(E);
  keepAlive();
  if (Error E = graphifyRelocations())
    return std::move(E);
  return std::move(G);
}

// NOS_GROUP_FIRST：同じ名前のグループは、先の一つだけを残す。グラフはオブジェクト
// 一つなので、ここではファイルの中で比べる（ファイルの間では、グループの
// シンボルが WEAK なので、ORC の弱い定義の扱いで一つになる）。親を捨てた
// セクションも捨てる。
void NOSLinkGraphBuilder::discardDuplicateGroups() {
  uint32_t NumSections = Obj.getNumberOfNOSSections();
  uint32_t NumGroups = Obj.getNumberOfNOSGroups();
  Discarded.assign(NumSections, false);
  std::vector<bool> DiscardedGroups(NumGroups, false);
  StringMap<uint32_t> FirstGroups;
  for (uint32_t I = 0; I < NumGroups; I++)
    DiscardedGroups[I] =
        !FirstGroups
             .try_emplace(Obj.getNOSSymbolName(Obj.getNOSGroup(I).symbol), I)
             .second;
  for (uint32_t I = 0; I < NumSections; I++) {
    uint32_t Group = Obj.getNOSSection(I).group;
    Discarded[I] = Group && DiscardedGroups[Group - 1];
  }
  for (bool Changed = true; Changed;) {
    Changed = false;
    for (uint32_t I = 0; I < NumSections; I++) {
      uint32_t Parent = Obj.getNOSSection(I).parent;
      if (!Discarded[I] && Parent && Discarded[Parent - 1]) {
        Discarded[I] = true;
        Changed = true;
      }
    }
  }
}

Error NOSLinkGraphBuilder::graphifySections() {
  uint32_t NumSections = Obj.getNumberOfNOSSections();
  Blocks.assign(NumSections, nullptr);
  BlockOffsets.assign(NumSections, 0);
  BlockStartSymbols.assign(NumSections, nullptr);
  TLSOffsets.assign(NumSections, 0);

  // グラフのセクションと、そこに入るセクション（入力の順）。
  MapVector<Section *, SmallVector<uint32_t, 0>> Members;
  DenseMap<Section *, uint32_t> Roles;
  for (uint32_t I = 0; I < NumSections; I++) {
    if (Discarded[I])
      continue;
    nos_section C = Obj.getNOSSection(I);
    StringRef Name = Obj.getNOSSectionName(I);
    std::optional<Place> P = placeOf(C, Name);
    if (!P)
      continue;
    if (isFileNamedRole(C.role) && isRoleSectionName(Name))
      return make_error<JITLinkError>(
          G->getName() + "：セクション " + Name + "：この名前は役割が " +
          NOS::roleName(C.role) + " のセクションには使えない（JIT のグラフで" +
          "は、役割から決まる名前）");
    Section *GS = G->findSectionByName(P->Name);
    if (!GS) {
      // グラフはセクションの名前を写さないので、名前をグラフに置く。
      GS = &G->createSection(G->allocateName(P->Name), P->Prot);
      if (P->NoAlloc)
        GS->setMemLifetime(orc::MemLifetime::NoAlloc);
      Roles[GS] = C.role;
    } else if (!canShareGraphSection(Roles[GS], C.role)) {
      return make_error<JITLinkError>(
          G->getName() + "：名前が " + Name +
          " のセクションの役割が揃わない（同じ名前のセクションは同じ役割で、" +
          "DATA と ZERO だけは並べられる）");
    }
    Members[GS].push_back(I);
  }

  // アドレス：グラフのセクションごとに、入るセクションを続けて並べる。
  uint64_t Cursor = 0;
  for (auto &[GS, Indices] : Members) {
    for (uint32_t I : Indices) {
      nos_section C = Obj.getNOSSection(I);
      uint64_t Align = uint64_t(1) << C.align_shift;
      uint64_t Address = alignTo(Cursor, Align);
      if (Address < Cursor || Address + C.bytes < Address)
        return make_error<JITLinkError>(
            G->getName() + "：セクション " + Obj.getNOSSectionName(I) +
            "：大きさがアドレスの範囲を超える");
      if (I == Indices.front())
        SectionStarts[GS] = Address;
      if (isZeroRole(C.role)) {
        Blocks[I] = &G->createZeroFillBlock(*GS, C.bytes,
                                            orc::ExecutorAddr(Address), Align, 0);
      } else {
        ArrayRef<uint8_t> Bytes = Obj.getNOSSectionContents(I);
        Blocks[I] = &G->createContentBlock(
            *GS,
            ArrayRef<char>(reinterpret_cast<const char *>(Bytes.data()),
                           Bytes.size()),
            orc::ExecutorAddr(Address), Align, 0);
      }
      Cursor = Address + C.bytes;
    }
  }

  // TLS ブロック：TLS_DATA のセクションを入力の順に、続けて TLS_ZERO の
  // セクションを入力の順に、それぞれのアラインメントで並べる。JIT のコードの
  // TLS ブロックはスレッドごとに実行側が作るので（NOS.h の
  // NOSTLSTemplateSectionName）、グラフの中ではマップしない一つのブロックにし、
  // 中身は fixup の後にテンプレートになる。
  uint64_t TLSBytes = 0, TLSAlign = 1;
  for (uint32_t Role : {NOS_ROLE_TLS_DATA, NOS_ROLE_TLS_ZERO}) {
    for (uint32_t I = 0; I < NumSections; I++) {
      nos_section C = Obj.getNOSSection(I);
      if (Discarded[I] || C.role != Role)
        continue;
      uint64_t Align = uint64_t(1) << C.align_shift;
      uint64_t Offset = alignTo(TLSBytes, Align);
      if (Offset < TLSBytes || Offset + C.bytes < Offset)
        return make_error<JITLinkError>(
            G->getName() + "：TLS ブロックの大きさがアドレスの範囲を超える");
      TLSOffsets[I] = Offset;
      TLSBytes = Offset + C.bytes;
      TLSAlign = std::max(TLSAlign, Align);
    }
  }
  if (TLSBytes) {
    // ディスクリプターの 2 語目は「番号 << 32 | ブロックの中のオフセット」。
    if (TLSBytes > (uint64_t(1) << 32))
      return make_error<JITLinkError>(
          G->getName() + "：TLS ブロックが 4 GiB を超える（ディスクリプターの" +
          "オフセットは 32 bit）");
    Section &TS = G->createSection(NOSTLSTemplateSectionName, orc::MemProt::Read);
    TS.setMemLifetime(orc::MemLifetime::NoAlloc);
    uint64_t Address = alignTo(Cursor, TLSAlign);
    Block &TB = G->createMutableContentBlock(TS, TLSBytes,
                                             orc::ExecutorAddr(Address),
                                             TLSAlign, 0);
    MutableArrayRef<char> Content = TB.getAlreadyMutableContent();
    for (uint32_t I = 0; I < NumSections; I++) {
      nos_section C = Obj.getNOSSection(I);
      if (Discarded[I] || !isTLSRole(C.role))
        continue;
      if (C.role == NOS_ROLE_TLS_DATA) {
        ArrayRef<uint8_t> Bytes = Obj.getNOSSectionContents(I);
        std::copy(Bytes.begin(), Bytes.end(),
                  Content.begin() + TLSOffsets[I]);
      }
      Blocks[I] = &TB;
      BlockOffsets[I] = TLSOffsets[I];
    }
    // TLS のシンボルは TLS のリロケーション（オフセットとディスクリプター）
    // だけが指し、辺はこのブロックに届かないので、ブロックを残す印を置く。
    G->addAnonymousSymbol(TB, 0, TLSBytes, false, true);
    Cursor = Address + TLSBytes;
  }
  NextAddress = Cursor;
  return Error::success();
}

// TLS のシンボルはイメージの間で引けない（docs/nos.md の 5.5）ので、グラフの
// 外に見せない。
Scope jitlink::getNOSSymbolScope(const object::NOSObjectFile &Obj,
                                 uint32_t SymbolIndex) {
  nos_symbol Y = Obj.getNOSSymbol(SymbolIndex);
  if (Y.section == NOS_SYMBOL_UNDEFINED || Y.binding == NOS_BINDING_LOCAL ||
      Y.type == NOS_SYMBOL_TLS || Y.type == NOS_SYMBOL_SECTION ||
      Y.type == NOS_SYMBOL_FILE || Obj.getNOSSymbolName(SymbolIndex).empty())
    return Scope::Local;
  if (Y.section != NOS_SYMBOL_ABSOLUTE) {
    uint32_t Role = Obj.getNOSSection(Y.section - 1).role;
    if (Role == NOS_ROLE_DEBUG || Role == NOS_ROLE_DECLARATION ||
        Role == NOS_ROLE_BLOB || Role == NOS_ROLE_STACK_SIZES)
      return Scope::Local;
  }
  return Y.visibility == NOS_VISIBILITY_EXPORTABLE ? Scope::Default
                                                   : Scope::Hidden;
}

Error NOSLinkGraphBuilder::graphifySymbols() {
  uint32_t NumSymbols = Obj.getNumberOfNOSSymbols();
  GraphSymbols.assign(NumSymbols, nullptr);
  StringMap<Symbol *> Externals;
  StringMap<Symbol *> Definitions;
  // 捨てたセクションに定義された、ローカルでないシンボル。
  SmallVector<uint32_t, 0> DiscardedDefinitions;

  auto External = [&](StringRef Name, bool Weak) -> Symbol & {
    Symbol *&S = Externals[Name];
    if (!S)
      S = &G->addExternalSymbol(Name, 0, Weak);
    else if (!Weak)
      S->setWeaklyReferenced(false);
    return *S;
  };

  for (uint32_t I = 0; I < NumSymbols; I++) {
    nos_symbol Y = Obj.getNOSSymbol(I);
    StringRef Name = Obj.getNOSSymbolName(I);
    if (Y.type == NOS_SYMBOL_FILE)
      continue;
    Linkage L = Y.binding == NOS_BINDING_WEAK ? Linkage::Weak : Linkage::Strong;
    Scope S = getNOSSymbolScope(Obj, I);
    if (Y.section == NOS_SYMBOL_UNDEFINED) {
      GraphSymbols[I] = &External(Name, Y.binding == NOS_BINDING_WEAK);
      continue;
    }
    Block *B = nullptr;
    uint64_t Offset = Y.value;
    if (Y.section != NOS_SYMBOL_ABSOLUTE) {
      B = Blocks[Y.section - 1];
      if (!B) {
        if (Discarded[Y.section - 1] && Y.binding != NOS_BINDING_LOCAL)
          DiscardedDefinitions.push_back(I);
        continue;
      }
      uint64_t Bytes = Obj.getNOSSection(Y.section - 1).bytes;
      if (Y.value + Y.size < Y.value || Y.value + Y.size > Bytes)
        return make_error<JITLinkError>(G->getName() + "：シンボル " + Name +
                                        "：セクションの外に出る");
      Offset += BlockOffsets[Y.section - 1];
      if (Y.type == NOS_SYMBOL_SECTION || Name.empty()) {
        GraphSymbols[I] =
            &G->addAnonymousSymbol(*B, Offset, Y.size, false, false);
        continue;
      }
    }
    if (S != Scope::Local && !Definitions.try_emplace(Name, nullptr).second)
      return make_error<JITLinkError>(G->getName() + "：シンボル " + Name +
                                      " の定義が二つある");
    Symbol &Sym =
        B ? G->addDefinedSymbol(*B, Offset, Name, Y.size, L, S,
                                Y.type == NOS_SYMBOL_FUNCTION, false)
          : G->addAbsoluteSymbol(Name, orc::ExecutorAddr(Y.value), Y.size, L,
                                 S, false);
    GraphSymbols[I] = &Sym;
    if (S != Scope::Local)
      Definitions[Name] = &Sym;
  }

  // 捨てたグループのシンボルは、残したグループの同じ名前の定義を指す。残した
  // グループに無い名前は、ほかで定義される名前として引く。
  for (uint32_t I : DiscardedDefinitions) {
    nos_symbol Y = Obj.getNOSSymbol(I);
    StringRef Name = Obj.getNOSSymbolName(I);
    if (Symbol *D = Definitions.lookup(Name))
      GraphSymbols[I] = D;
    else
      GraphSymbols[I] = &External(Name, Y.binding == NOS_BINDING_WEAK);
  }
  return Error::success();
}

Symbol &NOSLinkGraphBuilder::getBlockStartSymbol(uint32_t SectionIndex) {
  Symbol *&S = BlockStartSymbols[SectionIndex];
  if (!S)
    S = &G->addAnonymousSymbol(*Blocks[SectionIndex], BlockOffsets[SectionIndex],
                               0, false, false);
  return *S;
}

// 参照が無くても残るもの（lld/NOS の MarkLive と同じ規則）：RETAIN、INIT、FINI の
// セクション、親か子が残るセクション、参照された名前付きの配列。
void NOSLinkGraphBuilder::keepAlive() {
  for (uint32_t I = 0; I < Blocks.size(); I++) {
    Block *B = Blocks[I];
    if (!B)
      continue;
    nos_section C = Obj.getNOSSection(I);
    if ((C.flags & NOS_SECTION_RETAIN) || C.role == NOS_ROLE_INIT ||
        C.role == NOS_ROLE_FINI)
      G->addAnonymousSymbol(*B, 0, B->getSize(), false, true);
    // 親と子は一緒に残る。UNWIND は FDE ごとに EH フレームの段が決め、DEBUG は
    // DWARF を使う段が残す。親がマップしないセクションなら、つながりは無い。
    if (!C.parent || C.role == NOS_ROLE_UNWIND || C.role == NOS_ROLE_DEBUG ||
        !Blocks[C.parent - 1])
      continue;
    B->addEdge(Edge::KeepAlive, 0, getBlockStartSymbol(C.parent - 1), 0);
    Blocks[C.parent - 1]->addEdge(Edge::KeepAlive, 0, getBlockStartSymbol(I),
                                  0);
  }
  for (Symbol *S : G->external_symbols())
    if (SectionRangeSymbolDesc D = identifyNOSSectionStartAndEndSymbols(*G, *S);
        D.Sec)
      for (Block *B : D.Sec->blocks())
        G->addAnonymousSymbol(*B, 0, B->getSize(), false, true);
}

Error NOSLinkGraphBuilder::graphifyRelocations() {
  for (uint32_t I = 0; I < Blocks.size(); I++) {
    Block *B = Blocks[I];
    if (!B)
      continue;
    nos_section C = Obj.getNOSSection(I);
    for (uint64_t K = 0; K < C.relocation_count; K++) {
      nos_relocation R = Obj.getNOSRelocation(C.relocation_first + K);
      Symbol *Target = GraphSymbols[R.symbol];
      if (!Target)
        return relocationError(R, I,
                               "マップしないセクションか、捨てたグループの" +
                                   Twine("セクションのシンボルを指す"));
      if (Error E = addRelocation(R, I, *B, BlockOffsets[I] + R.offset, *Target))
        return E;
    }
  }
  return Error::success();
}

Expected<Symbol &>
NOSLinkGraphBuilder::getTLSOffsetSymbol(const nos_relocation &R,
                                        uint32_t SectionIndex) {
  nos_symbol Y = Obj.getNOSSymbol(R.symbol);
  if (Y.type != NOS_SYMBOL_TLS || Y.section == NOS_SYMBOL_UNDEFINED ||
      Y.section == NOS_SYMBOL_ABSOLUTE || !Blocks[Y.section - 1])
    return relocationError(R, SectionIndex,
                           "このオブジェクトの TLS のセクションに定義された" +
                               Twine("シンボルを指さない"));
  auto [It, Inserted] = TLSOffsetSymbols.try_emplace(R.symbol, nullptr);
  if (Inserted)
    It->second = &G->addAbsoluteSymbol(
        "tls_offset", orc::ExecutorAddr(TLSOffsets[Y.section - 1] + Y.value),
        0, Linkage::Strong, Scope::Local, false);
  return *It->second;
}

Expected<Symbol &>
NOSLinkGraphBuilder::getTLSDescriptor(const nos_relocation &R,
                                      uint32_t SectionIndex) {
  nos_symbol Y = Obj.getNOSSymbol(R.symbol);
  if (Y.type != NOS_SYMBOL_TLS || Y.section == NOS_SYMBOL_UNDEFINED ||
      Y.section == NOS_SYMBOL_ABSOLUTE || !Blocks[Y.section - 1])
    return relocationError(R, SectionIndex,
                           "このオブジェクトの TLS のセクションに定義された" +
                               Twine("シンボルを指さない"));
  auto [It, Inserted] = TLSDescriptors.try_emplace(R.symbol, nullptr);
  if (Inserted) {
    Section *DS = G->findSectionByName(NOSTLSDescriptorSectionName);
    if (!DS)
      DS = &G->createSection(NOSTLSDescriptorSectionName, orc::MemProt::Read);
    NextAddress = alignTo(NextAddress, 16);
    Block &B = G->createMutableContentBlock(
        *DS, 16, orc::ExecutorAddr(NextAddress), 16, 0);
    NextAddress += 16;
    support::endian::write64le(B.getAlreadyMutableContent().data() + 8,
                               TLSOffsets[Y.section - 1] + Y.value);
    It->second = &G->addAnonymousSymbol(B, 0, 16, false, false);
  }
  return *It->second;
}

Expected<int64_t>
NOSLinkGraphBuilder::getDwarfPartBias(const nos_relocation &R,
                                      uint32_t SectionIndex) {
  nos_symbol Y = Obj.getNOSSymbol(R.symbol);
  if (Y.section == NOS_SYMBOL_UNDEFINED || Y.section == NOS_SYMBOL_ABSOLUTE ||
      Obj.getNOSSection(Y.section - 1).role != NOS_ROLE_DEBUG ||
      !Blocks[Y.section - 1])
    return relocationError(R, SectionIndex,
                           "DWARF の部分の中のシンボルを指さない");
  return -static_cast<int64_t>(
      SectionStarts.lookup(&Blocks[Y.section - 1]->getSection()));
}

Error NOSLinkGraphBuilder::relocationError(const nos_relocation &R,
                                           uint32_t SectionIndex,
                                           const Twine &Why) const {
  return make_error<JITLinkError>(
      G->getName() + "：セクション " + Obj.getNOSSectionName(SectionIndex) +
      " の 0x" + Twine::utohexstr(R.offset) + " の " +
      getRelocationName(R.kind) + "（シンボル " +
      Obj.getNOSSymbolName(R.symbol) + "）：" + Why);
}
