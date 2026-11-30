//===- NOSObjectWriter.cpp ------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS のオブジェクト（nos.h の NOS_KIND_OBJECT）を書く。ファイルは
// struct nos_file、スライス一つ、スライスの中に struct nos_object、機能の
// 配列、テーブルの一覧、テーブル（STRINGS、SECTIONS、SYMBOLS、RELOCATIONS、
// GROUPS、あれば CONTRACT_SYMBOLS）、セクションの中身の順に置く。中身はセクションのアラインメントに
// 揃え、スライスの先頭は一番大きいアラインメントに揃える。
//
//===----------------------------------------------------------------------===//

#include "llvm/MC/MCNOSObjectWriter.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCSectionNOS.h"
#include "llvm/MC/MCSymbolNOS.h"
#include "llvm/MC/MCValue.h"
#include "llvm/Support/Alignment.h"
#include "llvm/Support/EndianStream.h"
#include "llvm/Support/raw_ostream.h"
#include <algorithm>
#include <cstddef>
#include <vector>

using namespace llvm;

MCNOSObjectTargetWriter::~MCNOSObjectTargetWriter() = default;

namespace {

struct RelocationEntry {
  uint64_t Offset;
  int64_t Addend;
  uint32_t Kind;
  /// シンボル自身か、セクションの先頭のシンボル（セクションのシンボルになる）。
  const MCSymbolNOS *Symbol;
};

/// NUL 終端の名前の並び。オフセット 0 は空の名前。
class StringTable {
  StringMap<uint32_t> Offsets;
  SmallString<0> Data;

public:
  StringTable() { Data.push_back('\0'); }

  uint32_t add(StringRef S) {
    if (S.empty())
      return 0;
    auto [It, Inserted] = Offsets.try_emplace(S, Data.size());
    if (Inserted) {
      Data += S;
      Data.push_back('\0');
    }
    return It->second;
  }

  StringRef data() const { return Data; }
};

struct SymbolEntry {
  uint32_t Name;
  uint32_t Section;
  uint64_t Value;
  uint64_t Size;
  uint8_t Binding;
  uint8_t Type;
  uint8_t Visibility;
};

class NOSObjectWriter final : public MCObjectWriter {
  std::unique_ptr<MCNOSObjectTargetWriter> TargetObjectWriter;
  raw_pwrite_stream &OS;
  DenseMap<const MCSectionNOS *, std::vector<RelocationEntry>> Relocations;
  /// TLS のリロケーションが指すシンボル。
  SmallPtrSet<const MCSymbolNOS *, 8> TLSSymbols;

  // writeObject の中で作る表。
  StringTable Strings;
  DenseMap<const MCSection *, uint32_t> SectionIndex;
  DenseMap<const MCSymbol *, uint32_t> SymbolIndex;
  std::vector<SymbolEntry> Symbols;

  bool isSectionSymbol(const MCSymbol &S) const {
    return S.isInSection() && S.getSection().getBeginSymbol() == &S;
  }
  bool inSymbolTable(const MCSymbolNOS &S,
                     const SmallPtrSetImpl<const MCSymbol *> &Groups) const;
  void addSymbol(const MCSymbolNOS &S);
  uint32_t symbolSection(const MCSymbolNOS &S) const;
  void checkSection(const MCSectionNOS &Sec) const;

public:
  NOSObjectWriter(std::unique_ptr<MCNOSObjectTargetWriter> MOTW,
                  raw_pwrite_stream &OS)
      : TargetObjectWriter(std::move(MOTW)), OS(OS) {}

  void setAssembler(MCAssembler *A) override {
    MCObjectWriter::setAssembler(A);
    TargetObjectWriter->setAssembler(A);
  }

  void reset() override {
    Relocations.clear();
    TLSSymbols.clear();
    MCObjectWriter::reset();
  }

  void recordRelocation(const MCFragment &F, const MCFixup &Fixup,
                        MCValue Target, uint64_t &FixedValue) override;
  bool isSymbolRefDifferenceFullyResolvedImpl(const MCSymbol &SymA,
                                              const MCFragment &FB, bool InSet,
                                              bool IsPCRel) const override;
  uint64_t writeObject() override;
};

} // end anonymous namespace

static bool isMergeSection(const MCSection &Sec) {
  return static_cast<const MCSectionNOS &>(Sec).getFlags() & NOS_SECTION_MERGE;
}

static bool isTLSRole(unsigned Role) {
  return Role == NOS_ROLE_TLS_DATA || Role == NOS_ROLE_TLS_ZERO;
}

void NOSObjectWriter::recordRelocation(const MCFragment &F,
                                       const MCFixup &Fixup, MCValue Target,
                                       uint64_t &FixedValue) {
  MCContext &Ctx = getContext();
  auto &Section = static_cast<const MCSectionNOS &>(*F.getParent());
  uint64_t FixupOffset = Asm->getFragmentOffset(F) + Fixup.getOffset();
  int64_t Addend = Target.getConstant();
  bool IsPCRel = Fixup.isPCRel();

  // A - B は、B が fixup のセクションにあれば、場所からの差 A - P に
  // (P - B) を足したものになる。
  if (const MCSymbol *SymB = Target.getSubSym()) {
    if (SymB->isUndefined()) {
      Ctx.reportError(Fixup.getLoc(), "引き算の式で引くシンボル '" +
                                          SymB->getName() +
                                          "' が定義されていない");
      return;
    }
    if (IsPCRel || &SymB->getSection() != &Section) {
      Ctx.reportError(Fixup.getLoc(),
                      "ほかのセクションのシンボルを引く差は .NOS で表せない");
      return;
    }
    IsPCRel = true;
    Addend += FixupOffset - Asm->getSymbolOffset(*SymB);
  }

  auto *SymA = static_cast<const MCSymbolNOS *>(Target.getAddSym());
  if (!SymA) {
    Ctx.reportError(Fixup.getLoc(),
                    ".NOS のリロケーションはシンボルを指す（定数の値には置けない）");
    return;
  }

  std::optional<MCNOSObjectTargetWriter::Relocation> R;
  if (mc::isRelocRelocation(Fixup.getKind())) {
    R = TargetObjectWriter->getLiteralRelocation(Fixup.getKind() -
                                                 FirstLiteralRelocationKind);
    if (!R) {
      Ctx.reportError(Fixup.getLoc(), "nos.h に無いリロケーションの種類");
      return;
    }
  } else {
    R = TargetObjectWriter->getRelocation(Fixup, Target, IsPCRel, Section,
                                          SymA);
    if (!R)
      return;
  }

  // シンボルの表に載らない一時シンボルは、セクションの先頭と addend にする。
  // MERGE のセクションでは、addend があると先頭と addend の和が別の要素を
  // 指しうるので、要素を名づける一時シンボルを表に載せる。
  const MCSymbolNOS *Symbol = SymA;
  if (!R->NeedsSymbol && SymA->isTemporary() && SymA->isInSection() &&
      (!isMergeSection(SymA->getSection()) || Addend == 0)) {
    Addend += Asm->getSymbolOffset(*SymA);
    Symbol =
        static_cast<const MCSymbolNOS *>(SymA->getSection().getBeginSymbol());
  }
  Symbol->setUsedInReloc();
  if (R->IsTLS)
    TLSSymbols.insert(Symbol);

  FixedValue = 0;
  Relocations[&Section].push_back({FixupOffset, Addend, R->Kind, Symbol});
}

bool NOSObjectWriter::isSymbolRefDifferenceFullyResolvedImpl(
    const MCSymbol &SA, const MCFragment &FB, bool InSet, bool IsPCRel) const {
  // .NOS には実行時の差し替えがないので、同じセクションの中は決まる。弱い
  // シンボルだけは、リンクで別のオブジェクトの定義に替わりうる。
  auto &SymA = static_cast<const MCSymbolNOS &>(SA);
  if (!InSet && SymA.isWeak())
    return false;
  return &SymA.getSection() == FB.getParent();
}

bool NOSObjectWriter::inSymbolTable(
    const MCSymbolNOS &S, const SmallPtrSetImpl<const MCSymbol *> &Groups) const {
  if (isSectionSymbol(S))
    return false;
  if (S.isUsedInReloc() || Groups.count(&S))
    return true;
  if (S.isVariable() && S.isUndefined()) {
    if (S.isExternal())
      getContext().reportError(SMLoc(), "シンボル '" + S.getName() +
                                            "' は定義されていないシンボルの"
                                            "別名で、.NOS で表せない");
    return false;
  }
  return !S.isTemporary();
}

uint32_t NOSObjectWriter::symbolSection(const MCSymbolNOS &S) const {
  if (S.isAbsolute())
    return NOS_SYMBOL_ABSOLUTE;
  if (S.isUndefined())
    return NOS_SYMBOL_UNDEFINED;
  return SectionIndex.lookup(&S.getSection()) + 1;
}

void NOSObjectWriter::addSymbol(const MCSymbolNOS &S) {
  MCContext &Ctx = getContext();
  if (S.isTemporary() && S.isUndefined()) {
    Ctx.reportError(SMLoc(), "一時シンボル " + S.getName() +
                                 " が定義されていない");
    return;
  }
  if (S.isCommon()) {
    Ctx.reportError(SMLoc(), ".NOS に common シンボルは無い：" +
                                 S.getName());
    return;
  }

  const auto *Base = static_cast<const MCSymbolNOS *>(Asm->getBaseSymbol(S));
  const MCSectionNOS *Sec =
      S.isInSection() ? static_cast<const MCSectionNOS *>(&S.getSection())
                      : nullptr;

  SymbolEntry E;
  E.Name = Strings.add(S.getName());
  E.Section = symbolSection(S);
  E.Value = 0;
  if (E.Section != NOS_SYMBOL_UNDEFINED)
    Asm->getSymbolOffset(S, E.Value);

  const MCExpr *SizeExpr = S.getSize();
  if (!SizeExpr && Base && Base != &S)
    SizeExpr = Base->getSize();
  E.Size = 0;
  if (SizeExpr) {
    int64_t Size;
    if (!SizeExpr->evaluateKnownAbsolute(Size, *Asm))
      Ctx.reportError(SMLoc(), "シンボル " + S.getName() +
                                   " の大きさが定数の式でない");
    E.Size = Size;
  }

  E.Type = S.getType();
  if (E.Type == NOS_SYMBOL_NONE && Base && Base != &S)
    E.Type = Base->getType();
  bool TLSPlace = Sec && isTLSRole(Sec->getRole());
  if (TLSPlace || TLSSymbols.count(&S)) {
    if (E.Type == NOS_SYMBOL_FUNCTION)
      Ctx.reportError(SMLoc(), "関数のシンボル " + S.getName() +
                                   " を TLS として参照している");
    E.Type = NOS_SYMBOL_TLS;
  }
  if (E.Type == NOS_SYMBOL_TLS && Sec && !TLSPlace)
    Ctx.reportError(SMLoc(), "TLS のシンボル " + S.getName() +
                                 " が TLS のセクションの外にある");

  E.Binding = S.getBinding();
  if (E.Binding == NOS_BINDING_LOCAL && S.isUndefined())
    E.Binding = NOS_BINDING_GLOBAL;
  // 見え方を持つのは、定義された GLOBAL と WEAK のシンボルだけ（nos.h の
  // enum nos_visibility の上の注釈）。
  if (E.Binding == NOS_BINDING_LOCAL)
    E.Visibility = NOS_VISIBILITY_IMAGE;
  else if (E.Section == NOS_SYMBOL_UNDEFINED)
    E.Visibility = NOS_VISIBILITY_EXPORTABLE;
  else
    E.Visibility = S.getVisibility();

  SymbolIndex[&S] = Symbols.size();
  Symbols.push_back(E);
}

void NOSObjectWriter::checkSection(const MCSectionNOS &Sec) const {
  MCContext &Ctx = getContext();
  StringRef Name = Sec.getName();
  unsigned Role = Sec.getRole();
  // 名前が nos. で始まるセクションと DECLARATION のセクションは同じもの
  // （nos.h の「宣言」）。
  if (Name.starts_with("nos.") != (Role == NOS_ROLE_DECLARATION))
    Ctx.reportError(SMLoc(), "セクション " + Name +
                                 "：名前が nos. で始まるセクションだけが宣言"
                                 "（@declaration）になる");
  if (Role == NOS_ROLE_DECLARATION && !NOS::isDeclarationName(Name))
    Ctx.reportError(SMLoc(), "セクション " + Name +
                                 " は nos.h の宣言の名前（NOS_SECTION_*）で"
                                 "ない");
  if (Role == NOS_ROLE_DEBUG && !Sec.getDwarfPart())
    Ctx.reportError(SMLoc(),
                    "DEBUG のセクション " + Name + " に DWARF の部分が無い");
  if ((Sec.getFlags() & NOS_SECTION_STRINGS) &&
      !(Sec.getFlags() & NOS_SECTION_MERGE))
    Ctx.reportError(SMLoc(), "セクション " + Name +
                                 " は merge なしで strings を持つ");
  if (Sec.getFlags() & NOS_SECTION_MERGE) {
    uint64_t Bytes = Asm->getSectionAddressSize(Sec);
    if (!Sec.getEntryBytes() || Bytes % Sec.getEntryBytes())
      Ctx.reportError(SMLoc(), "セクション " + Name +
                                   " の大きさが merge の要素の大きさの倍数で"
                                   "ない");
  }
  // 巻き戻しの記録（nos.h の NOS_ROLE_UNWIND の下の注釈）。
  if (Role == NOS_ROLE_UNWIND) {
    if (!Sec.getParent())
      Ctx.reportError(SMLoc(), "巻き戻しの記録のセクション " + Name +
                                   " に親（関数のセクション）が無い");
    if (Asm->getSectionAddressSize(Sec) % sizeof(nos_unwind))
      Ctx.reportError(SMLoc(), "巻き戻しの記録のセクション " + Name +
                                   " の大きさが記録（80 byte）の倍数でない");
    if (Sec.getAlign() != Align(8))
      Ctx.reportError(SMLoc(), "巻き戻しの記録のセクション " + Name +
                                   " のアラインメントが 8 でない");
  }
  if (Log2(Sec.getAlign()) > 30)
    Ctx.reportError(SMLoc(), "セクション " + Name +
                                 " のアラインメントが 1 << 30 を超える");
  // DECLARATION と BLOB のセクションはアドレスを持たないので、その中の
  // リロケーションと、その中のシンボルを指すリロケーションは、リンクできない
  // （nos.h の enum nos_role の下の注釈）。
  auto It = Relocations.find(&Sec);
  if (It != Relocations.end()) {
    if (!It->second.empty() &&
        (Role == NOS_ROLE_DECLARATION || Role == NOS_ROLE_BLOB))
      Ctx.reportError(SMLoc(), "セクション " + Name +
                                   " がリロケーションを持つ（宣言と BLOB は"
                                   "アドレスを持たない）");
    if (Role == NOS_ROLE_STACK_SIZES)
      for (const RelocationEntry &R : It->second)
        if (R.Kind != NOS_X86_64_ABS64)
          Ctx.reportError(SMLoc(), "セクション " + Name +
                                       "：フレームの記録のリロケーションは "
                                       "ABS64 だけ");
    if (Role == NOS_ROLE_UNWIND)
      for (const RelocationEntry &R : It->second) {
        uint64_t Field = R.Offset % sizeof(nos_unwind);
        if (R.Kind != NOS_X86_64_IMAGE64)
          Ctx.reportError(SMLoc(), "セクション " + Name +
                                       "：巻き戻しの記録のリロケーションは "
                                       "IMAGE64（.quad sym@IMGREL）だけ");
        else if (Field != offsetof(nos_unwind, start) &&
                 Field != offsetof(nos_unwind, language))
          Ctx.reportError(SMLoc(), "セクション " + Name +
                                       "：巻き戻しの記録のリロケーションは "
                                       "start と language の欄だけ");
      }
    for (const RelocationEntry &R : It->second) {
      if (!R.Symbol->isInSection())
        continue;
      unsigned TargetRole =
          static_cast<const MCSectionNOS &>(R.Symbol->getSection()).getRole();
      if (TargetRole == NOS_ROLE_DECLARATION || TargetRole == NOS_ROLE_BLOB)
        Ctx.reportError(SMLoc(), "セクション " + Name + " のリロケーションが " +
                                     R.Symbol->getSection().getName() +
                                     " の中を指す（宣言と BLOB はアドレスを"
                                     "持たない）");
    }
  }
  if (const MCSymbolNOS *Parent = Sec.getParent()) {
    if (!Parent->isInSection())
      Ctx.reportError(SMLoc(), "セクション " + Name + " の親（" +
                                   Parent->getName() +
                                   "）がセクションの中に定義されていない");
    else if (&Parent->getSection() == &Sec)
      Ctx.reportError(SMLoc(), "セクション " + Name + " の親が自分自身");
  }
}

uint64_t NOSObjectWriter::writeObject() {
  MCContext &Ctx = getContext();
  Strings = StringTable();
  SectionIndex.clear();
  SymbolIndex.clear();
  Symbols.clear();

  // セクションの番号。
  std::vector<const MCSectionNOS *> Sections;
  for (const MCSection &S : *Asm) {
    auto &Sec = static_cast<const MCSectionNOS &>(S);
    SectionIndex[&Sec] = Sections.size();
    Sections.push_back(&Sec);
  }

  // グループ（同じシンボルのグループは一つ）。
  SmallPtrSet<const MCSymbol *, 8> GroupSymbols;
  std::vector<const MCSymbolNOS *> Groups;
  DenseMap<const MCSymbol *, uint32_t> GroupIndex;
  for (const MCSectionNOS *Sec : Sections) {
    const MCSymbolNOS *G = Sec->getGroup();
    if (!G || !GroupSymbols.insert(G).second)
      continue;
    if (!G->isInSection())
      Ctx.reportError(SMLoc(), "グループを名づけるシンボル " + G->getName() +
                                   " がこのオブジェクトに定義されていない");
    GroupIndex[G] = Groups.size();
    Groups.push_back(G);
  }

  // シンボル：元のファイルの名前、セクション、ローカル、ほかの順。
  for (const std::pair<std::string, size_t> &File : getFileNames())
    Symbols.push_back({Strings.add(File.first), NOS_SYMBOL_ABSOLUTE, 0, 0,
                       NOS_BINDING_LOCAL, NOS_SYMBOL_FILE,
                       NOS_VISIBILITY_IMAGE});
  for (const MCSectionNOS *Sec : Sections) {
    const MCSymbol *Begin = Sec->getBeginSymbol();
    if (!Begin->isUsedInReloc())
      continue;
    SymbolIndex[Begin] = Symbols.size();
    Symbols.push_back({0, SectionIndex.lookup(Sec) + 1, 0, 0,
                       NOS_BINDING_LOCAL, NOS_SYMBOL_SECTION,
                       NOS_VISIBILITY_IMAGE});
  }
  std::vector<const MCSymbolNOS *> Others;
  for (const MCSymbol &Sym : Asm->symbols()) {
    auto &S = static_cast<const MCSymbolNOS &>(Sym);
    if (!inSymbolTable(S, GroupSymbols))
      continue;
    if (S.getBinding() == NOS_BINDING_LOCAL && !S.isUndefined())
      addSymbol(S);
    else
      Others.push_back(&S);
  }
  for (const MCSymbolNOS *S : Others)
    addSymbol(*S);

  for (const MCSectionNOS *Sec : Sections)
    checkSection(*Sec);
  if (Ctx.hadError())
    return 0;

  SmallVector<uint16_t, 0> Features = TargetObjectWriter->getFeatures();

  // テーブルの中身。
  SmallString<0> SectionTable, SymbolTable, RelocationTable, GroupTable;
  raw_svector_ostream SectionOS(SectionTable), SymbolOS(SymbolTable),
      RelocationOS(RelocationTable), GroupOS(GroupTable);
  support::endian::Writer SectionW(SectionOS, llvm::endianness::little);
  support::endian::Writer SymbolW(SymbolOS, llvm::endianness::little);
  support::endian::Writer RelocationW(RelocationOS, llvm::endianness::little);
  support::endian::Writer GroupW(GroupOS, llvm::endianness::little);

  for (const SymbolEntry &E : Symbols) {
    SymbolW.write<uint32_t>(E.Name);
    SymbolW.write<uint32_t>(E.Section);
    SymbolW.write<uint64_t>(E.Value);
    SymbolW.write<uint64_t>(E.Size);
    SymbolW.write<uint8_t>(E.Binding);
    SymbolW.write<uint8_t>(E.Type);
    SymbolW.write<uint8_t>(E.Visibility);
    SymbolW.write<uint8_t>(0);
    SymbolW.write<uint32_t>(0);
  }
  for (const MCSymbolNOS *G : Groups) {
    GroupW.write<uint32_t>(SymbolIndex.lookup(G));
    GroupW.write<uint32_t>(NOS_GROUP_FIRST);
  }

  // 契約の宣言への参照：表に載った未定義のシンボルの分だけ、番号の順に。
  // 定義されたシンボルの記録は、このオブジェクトの中で解決するので捨てる。
  std::vector<std::pair<uint32_t, const MCSymbolNOS *>> ContractList;
  for (const auto &[Sym, Index] : SymbolIndex) {
    auto *S = static_cast<const MCSymbolNOS *>(Sym);
    if (S->hasContract() && Symbols[Index].Section == NOS_SYMBOL_UNDEFINED)
      ContractList.push_back({Index, S});
  }
  llvm::sort(ContractList, [](const auto &A, const auto &B) {
    return A.first < B.first;
  });
  SmallString<0> ContractTable;
  raw_svector_ostream ContractOS(ContractTable);
  support::endian::Writer ContractW(ContractOS, llvm::endianness::little);
  for (const auto &[Index, S] : ContractList) {
    ContractW.write<uint32_t>(Index);
    ContractW.write<uint32_t>(Strings.add(S->getContractProvider()));
    ContractW.write<uint32_t>(S->getContractMajor());
    ContractW.write<uint32_t>(S->getContractSince());
  }

  // 置き方：スライスの中で、ヘッダー、機能、テーブルの一覧、テーブル、
  // セクションの中身の順。
  const unsigned TableCount = ContractList.empty() ? 5 : 6;
  uint64_t FeaturesAt = sizeof(nos_object);
  uint64_t TableListAt =
      alignTo(FeaturesAt + Features.size() * sizeof(uint16_t), 8);
  uint64_t StringsAt = TableListAt + TableCount * sizeof(nos_table);

  // リロケーションはセクションの順に、セクションの中はオフセットの順に並べる。
  std::vector<std::pair<uint64_t, uint64_t>> RelocationRange;
  uint64_t RelocationCount = 0;
  for (const MCSectionNOS *Sec : Sections) {
    auto It = Relocations.find(Sec);
    uint64_t First = RelocationCount;
    if (It != Relocations.end()) {
      std::vector<RelocationEntry> &List = It->second;
      llvm::stable_sort(List, [](const RelocationEntry &A,
                                 const RelocationEntry &B) {
        return A.Offset < B.Offset;
      });
      for (const RelocationEntry &R : List) {
        RelocationW.write<uint64_t>(R.Offset);
        RelocationW.write<int64_t>(R.Addend);
        RelocationW.write<uint32_t>(R.Kind);
        RelocationW.write<uint32_t>(SymbolIndex.lookup(R.Symbol));
      }
      RelocationCount += List.size();
    }
    RelocationRange.push_back({First, RelocationCount - First});
  }

  // セクションの名前を先に STRINGS に入れてから、STRINGS の大きさを決める。
  std::vector<uint32_t> SectionNames;
  for (const MCSectionNOS *Sec : Sections)
    SectionNames.push_back(Strings.add(Sec->getName()));
  StringRef StringData = Strings.data();

  uint64_t SectionsAt = alignTo(StringsAt + StringData.size(), 8);
  uint64_t SymbolsAt =
      alignTo(SectionsAt + Sections.size() * sizeof(nos_section), 8);
  uint64_t RelocationsAt = SymbolsAt + SymbolTable.size();
  uint64_t GroupsAt = RelocationsAt + RelocationTable.size();
  uint64_t ContractsAt = GroupsAt + GroupTable.size();
  uint64_t ContentAt = ContractsAt + ContractTable.size();

  Align SliceAlign(8);
  std::vector<uint64_t> ContentOffset;
  uint64_t End = ContentAt;
  for (const MCSectionNOS *Sec : Sections) {
    if (Sec->isBssSection()) {
      ContentOffset.push_back(0);
      continue;
    }
    SliceAlign = std::max(SliceAlign, Sec->getAlign());
    End = alignTo(End, Sec->getAlign());
    ContentOffset.push_back(End);
    End += Asm->getSectionFileSize(*Sec);
  }

  for (size_t I = 0; I != Sections.size(); ++I) {
    const MCSectionNOS *Sec = Sections[I];
    unsigned Flags = Sec->getFlags();
    SectionW.write<uint32_t>(SectionNames[I]);
    SectionW.write<uint32_t>(Sec->getRole());
    SectionW.write<uint32_t>(Log2(Sec->getAlign()));
    SectionW.write<uint32_t>(Flags);
    SectionW.write<uint32_t>(Sec->getGroup() ? GroupIndex.lookup(Sec->getGroup()) + 1
                                             : 0);
    SectionW.write<uint32_t>(
        Sec->getParent()
            ? SectionIndex.lookup(&Sec->getParent()->getSection()) + 1
            : 0);
    SectionW.write<uint32_t>((Flags & NOS_SECTION_MERGE) ? Sec->getEntryBytes()
                                                         : 0);
    bool Structor =
        Sec->getRole() == NOS_ROLE_INIT || Sec->getRole() == NOS_ROLE_FINI;
    SectionW.write<uint32_t>(Structor ? Sec->getPriority() : 0);
    SectionW.write<uint32_t>(
        Sec->getRole() == NOS_ROLE_DEBUG ? Sec->getDwarfPart() : 0);
    SectionW.write<uint32_t>(0);
    SectionW.write<uint64_t>(ContentOffset[I]);
    SectionW.write<uint64_t>(Asm->getSectionAddressSize(*Sec));
    SectionW.write<uint64_t>(RelocationRange[I].first);
    SectionW.write<uint64_t>(RelocationRange[I].second);
  }

  uint64_t HeadEnd = sizeof(nos_file) + sizeof(nos_slice);
  uint64_t SliceOffset = alignTo(HeadEnd, SliceAlign);
  uint64_t SliceBytes = End;

  uint64_t Start = OS.tell();
  support::endian::Writer W(OS, llvm::endianness::little);
  static const uint8_t Magic[8] = {NOS_MAGIC_BYTES};

  // struct nos_file
  W.OS.write(reinterpret_cast<const char *>(Magic), sizeof(Magic));
  W.write<uint32_t>(NOS_FORMAT);
  W.write<uint32_t>(NOS_KIND_OBJECT);
  W.write<uint32_t>(sizeof(nos_file));
  W.write<uint32_t>(1);
  W.write<uint32_t>(sizeof(nos_slice));
  W.write<uint32_t>(0);
  W.write<uint32_t>(sizeof(nos_table));
  W.write<uint32_t>(0);
  W.write<uint64_t>(sizeof(nos_file));
  W.write<uint64_t>(0);

  // struct nos_slice
  W.write<uint32_t>(TargetObjectWriter->getMachine());
  W.write<uint32_t>(0);
  W.write<uint64_t>(SliceOffset);
  W.write<uint64_t>(SliceBytes);
  W.write<uint64_t>(0);
  W.OS.write_zeros(SliceOffset - HeadEnd);

  // struct nos_object
  W.write<uint32_t>(sizeof(nos_object));
  W.write<uint32_t>(TableCount);
  W.write<uint32_t>(sizeof(nos_table));
  W.write<uint32_t>(Features.size());
  W.write<uint64_t>(FeaturesAt);
  W.write<uint64_t>(TableListAt);
  for (uint16_t F : Features)
    W.write<uint16_t>(F);
  W.OS.write_zeros(TableListAt - FeaturesAt - Features.size() * 2);

  auto writeTable = [&](uint32_t Type, uint32_t Flags, uint32_t EntryBytes,
                        uint64_t Offset, uint64_t Bytes) {
    W.write<uint32_t>(Type);
    W.write<uint32_t>(Flags);
    W.write<uint32_t>(EntryBytes);
    W.write<uint32_t>(0);
    W.write<uint64_t>(Offset);
    W.write<uint64_t>(Bytes);
  };
  writeTable(NOS_OBJECT_STRINGS, 0, 0, StringsAt, StringData.size());
  writeTable(NOS_OBJECT_SECTIONS, NOS_TABLE_CRITICAL, sizeof(nos_section),
             SectionsAt, SectionTable.size());
  writeTable(NOS_OBJECT_SYMBOLS, NOS_TABLE_CRITICAL, sizeof(nos_symbol),
             SymbolsAt, SymbolTable.size());
  writeTable(NOS_OBJECT_RELOCATIONS, NOS_TABLE_CRITICAL,
             sizeof(nos_relocation), RelocationsAt, RelocationTable.size());
  writeTable(NOS_OBJECT_GROUPS, NOS_TABLE_CRITICAL, sizeof(nos_group),
             GroupsAt, GroupTable.size());
  if (!ContractList.empty())
    writeTable(NOS_OBJECT_CONTRACT_SYMBOLS, 0, sizeof(nos_contract_symbol),
               ContractsAt, ContractTable.size());

  W.OS << StringData;
  W.OS.write_zeros(SectionsAt - StringsAt - StringData.size());
  W.OS << SectionTable;
  W.OS.write_zeros(SymbolsAt - SectionsAt - SectionTable.size());
  W.OS << SymbolTable << RelocationTable << GroupTable << ContractTable;

  uint64_t At = ContentAt;
  for (size_t I = 0; I != Sections.size(); ++I) {
    const MCSectionNOS *Sec = Sections[I];
    if (Sec->isBssSection())
      continue;
    W.OS.write_zeros(ContentOffset[I] - At);
    Asm->writeSectionData(W.OS, Sec);
    At = ContentOffset[I] + Asm->getSectionFileSize(*Sec);
  }
  return OS.tell() - Start;
}

std::unique_ptr<MCObjectWriter>
llvm::createNOSObjectWriter(std::unique_ptr<MCNOSObjectTargetWriter> MOTW,
                            raw_pwrite_stream &OS) {
  return std::make_unique<NOSObjectWriter>(std::move(MOTW), OS);
}
