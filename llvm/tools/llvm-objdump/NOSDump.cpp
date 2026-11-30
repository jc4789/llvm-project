//===-- NOSDump.cpp - .NOS-specific dumper ----------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// llvm-objdump の .NOS（オブジェクトとイメージのスライス）のリロケーションの値と、
/// 巻き戻しの記録と言語の表の表示。
///
//===----------------------------------------------------------------------===//

#include "NOSDump.h"

#include "llvm-objdump.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/Demangle/Demangle.h"
#include "llvm/Object/NOS.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/raw_ostream.h"
#include <cstddef>
#include <optional>
#include <set>

using namespace llvm;
using namespace llvm::object;

/// シンボルの名前（セクションのシンボルはセクションの名前）と、0 でない A。シンボルの
/// 無いリロケーション（イメージのベースリロケーション）は、ベース 0 での値。
Error objdump::getNOSRelocationValueString(const NOSObjectFileBase *Obj,
                                           const RelocationRef &RelRef,
                                           SmallVectorImpl<char> &Result) {
  int64_t Addend = Obj->getRelocationAddend(RelRef.getRawDataRefImpl());
  std::string FmtBuf;
  raw_string_ostream Fmt(FmtBuf);
  symbol_iterator SI = RelRef.getSymbol();
  if (SI == Obj->symbol_end()) {
    Fmt << format("0x%" PRIx64, static_cast<uint64_t>(Addend));
  } else {
    Expected<SymbolRef::Type> Type = SI->getType();
    if (!Type)
      return Type.takeError();
    if (*Type == SymbolRef::ST_Debug) {
      Expected<section_iterator> Sec = SI->getSection();
      if (!Sec)
        return Sec.takeError();
      Expected<StringRef> Name = (*Sec)->getName();
      if (!Name)
        return Name.takeError();
      Fmt << *Name;
    } else {
      Expected<StringRef> Name = SI->getName();
      if (!Name)
        return Name.takeError();
      Fmt << (objdump::Demangle ? demangle(*Name) : *Name);
    }
    if (Addend != 0)
      Fmt << (Addend < 0 ? "-" : "+")
          << format("0x%" PRIx64, Addend < 0 ? -static_cast<uint64_t>(Addend)
                                            : static_cast<uint64_t>(Addend));
  }
  Result.append(FmtBuf.begin(), FmtBuf.end());
  return Error::success();
}

//===----------------------------------------------------------------------===//
// 巻き戻しの記録と言語の表（docs/nocturne-native-abi.md の §0）
//===----------------------------------------------------------------------===//

namespace {

std::string hex(uint64_t V) { return "0x" + utohexstr(V); }

/// 符号付きの差の表示（"+0x10"、"-0x8"）。
std::string signedHex(uint64_t V) {
  int64_t S = static_cast<int64_t>(V);
  return (S < 0 ? "- " : "+ ") + hex(S < 0 ? uint64_t(0) - V : V);
}

/// 記録と言語の表の中の場所。イメージでは Space は 0 で、Offset はイメージの
/// ベースからのアドレス。オブジェクトでは Space はセクションの番号で、Offset は
/// セクションの中のオフセット。
struct Loc {
  uint64_t Space = 0;
  uint64_t Offset = 0;
  Loc operator+(uint64_t N) const { return {Space, Offset + N}; }
};

/// 記録と言語の表の 64 bit の欄の読み手。イメージでは欄の値（ベースからの
/// オフセット）を、オブジェクトでは欄のリロケーションの先を読む。
class UnwindReader {
public:
  virtual ~UnwindReader() = default;
  /// 場所 At から Bytes byte が、読める範囲に入っているか。
  virtual bool readable(Loc At, uint64_t Bytes) const = 0;
  /// 場所 At の 64 bit の欄の中身。読めなければ空。
  virtual std::optional<uint64_t> value(Loc At) const = 0;
  /// 場所の欄が指す先の表示。Optional なら 0 は「なし」（記録の start は
  /// 0 がイメージの先頭を指すので Optional でない）。
  virtual std::string target(Loc At, bool Optional) const = 0;
  /// 場所の欄が指す先の場所（表を続けて読むため）。指さなければ空。
  virtual std::optional<Loc> follow(Loc At) const = 0;
  /// 型の情報と handler の 8 byte の欄（At の欄が指す先）の中身の表示。
  /// At の欄が 0 なら Empty。
  virtual std::string slot(Loc At, StringRef Empty) const = 0;
};

/// 名前を、Demangle の指定に従って書く。
std::string name(StringRef N) {
  return objdump::Demangle ? demangle(N) : N.str();
}

/// イメージ：場所はベースからのアドレス。
class ImageUnwindReader final : public UnwindReader {
  const NOSImageFile &O;
  std::vector<std::pair<uint64_t, StringRef>> Symbols;
  struct Area {
    uint64_t Address, End;
    StringRef Name;
  };
  std::vector<Area> Sections;
  DenseMap<uint64_t, StringRef> ImportSlots;

  const Area *area(uint64_t Address) const {
    for (const Area &A : Sections)
      if (Address >= A.Address && Address - A.Address < A.End - A.Address)
        return &A;
    return nullptr;
  }

public:
  explicit ImageUnwindReader(const NOSImageFile &O) : O(O) {
    for (const SymbolRef &S : O.symbols()) {
      Expected<StringRef> Name = S.getName();
      Expected<uint64_t> Address = S.getAddress();
      Expected<section_iterator> Sec = S.getSection();
      if (!Name || !Address || !Sec) {
        consumeError(Name.takeError());
        consumeError(Address.takeError());
        consumeError(Sec.takeError());
        continue;
      }
      if (*Sec != O.section_end())
        Symbols.push_back({*Address, *Name});
    }
    llvm::sort(Symbols);
    for (const SectionRef &Sec : O.sections()) {
      Expected<StringRef> Name = Sec.getName();
      if (!Name) {
        consumeError(Name.takeError());
        continue;
      }
      Sections.push_back(
          {Sec.getAddress(), Sec.getAddress() + Sec.getSize(), *Name});
    }
    for (const SectionRef &Sec : O.sections())
      for (const RelocationRef &R : Sec.relocations()) {
        symbol_iterator Sym = R.getSymbol();
        if (Sym == O.symbol_end())
          continue;
        if (Expected<StringRef> Name = Sym->getName())
          ImportSlots[R.getOffset()] = *Name;
        else
          consumeError(Name.takeError());
      }
  }

  /// アドレスを、同じセクションの直前のシンボルからの差で書く。シンボルが
  /// 無ければセクションからの差で書く。
  std::string where(uint64_t Address) const {
    std::string Text = hex(Address);
    const Area *In = area(Address);
    if (!In)
      return Text + "（セクションの外）";
    auto It = llvm::upper_bound(Symbols, std::make_pair(Address, StringRef()),
                                [](const auto &A, const auto &B) {
                                  return A.first < B.first;
                                });
    if (It == Symbols.begin() || std::prev(It)->first < In->Address) {
      Text += "（" + In->Name.str();
      if (Address != In->Address)
        Text += "+" + hex(Address - In->Address);
      return Text + "）";
    }
    --It;
    Text += "（" + name(It->second);
    if (Address != It->first)
      Text += "+" + hex(Address - It->first);
    return Text + "）";
  }

  bool readable(Loc At, uint64_t Bytes) const override {
    return O.getImageContents(At.Offset, Bytes).size() == Bytes;
  }
  std::optional<uint64_t> value(Loc At) const override {
    ArrayRef<uint8_t> B = O.getImageContents(At.Offset, 8);
    if (B.size() != 8)
      return std::nullopt;
    return support::endian::read64le(B.data());
  }
  std::string target(Loc At, bool Optional) const override {
    std::optional<uint64_t> V = value(At);
    if (!V)
      return "（読めない）";
    return *V || !Optional ? where(*V) : "なし";
  }
  std::optional<Loc> follow(Loc At) const override {
    std::optional<uint64_t> V = value(At);
    if (!V || !*V)
      return std::nullopt;
    return Loc{0, *V};
  }
  std::string slot(Loc At, StringRef Empty) const override {
    std::optional<uint64_t> Slot = value(At);
    if (!Slot)
      return "（読めない）";
    if (!*Slot)
      return Empty.str();
    std::string Text = "欄 " + hex(*Slot) + " → ";
    auto Import = ImportSlots.find(*Slot);
    if (Import != ImportSlots.end())
      return Text + "インポート " + name(Import->second);
    ArrayRef<uint8_t> B = O.getImageContents(*Slot, 8);
    if (B.size() != 8)
      return Text + "（欄がイメージの外）";
    return Text + where(support::endian::read64le(B.data()));
  }
};

/// オブジェクト：場所はセクションの番号とセクションの中のオフセット。
class ObjectUnwindReader final : public UnwindReader {
  const NOSObjectFile &O;
  struct Target {
    uint32_t Symbol;
    int64_t Addend;
    uint32_t Kind;
  };
  /// セクションごとの、オフセット → リロケーション。
  std::vector<DenseMap<uint64_t, Target>> Relocs;

public:
  explicit ObjectUnwindReader(const NOSObjectFile &O) : O(O) {
    Relocs.resize(O.getNumberOfNOSSections());
    for (uint32_t I = 0; I < O.getNumberOfNOSSections(); I++) {
      nos_section S = O.getNOSSection(I);
      for (uint64_t K = 0; K < S.relocation_count; K++) {
        nos_relocation R = O.getNOSRelocation(S.relocation_first + K);
        Relocs[I][R.offset] = {R.symbol, R.addend, R.kind};
      }
    }
  }

  const Target *reloc(Loc At) const {
    if (At.Space >= Relocs.size())
      return nullptr;
    auto It = Relocs[At.Space].find(At.Offset);
    return It == Relocs[At.Space].end() ? nullptr : &It->second;
  }
  /// リロケーションの先の表示。Expected は、その欄で正しい種類。
  std::string describe(const Target &T, uint32_t Expected) const {
    nos_symbol S = O.getNOSSymbol(T.Symbol);
    std::string Name = S.type == NOS_SYMBOL_SECTION && S.section &&
                               S.section != NOS_SYMBOL_ABSOLUTE
                           ? O.getNOSSectionName(S.section - 1).str()
                           : O.getNOSSymbolName(T.Symbol).str();
    if (objdump::Demangle)
      Name = demangle(Name);
    int64_t A = T.Addend + (S.type == NOS_SYMBOL_SECTION ? int64_t(S.value) : 0);
    std::string Text = Name;
    if (A)
      Text += (A < 0 ? "-" : "+") + hex(A < 0 ? uint64_t(0) - uint64_t(A)
                                              : uint64_t(A));
    if (T.Kind == Expected)
      return Text;
    StringRef Kind = nosX86_64RelocationName(T.Kind);
    Text += "（" + (Kind.empty() ? "不明な種類 " + std::to_string(T.Kind)
                                 : Kind.str());
    Text += "：この欄は " + nosX86_64RelocationName(Expected).str() +
            " のはず";
    return Text + "）";
  }

  bool readable(Loc At, uint64_t Bytes) const override {
    if (At.Space >= O.getNumberOfNOSSections())
      return false;
    uint64_t Size = O.getNOSSectionContents(At.Space).size();
    return At.Offset <= Size && Bytes <= Size - At.Offset;
  }
  std::optional<uint64_t> value(Loc At) const override {
    if (!readable(At, 8))
      return std::nullopt;
    return support::endian::read64le(
        O.getNOSSectionContents(At.Space).data() + At.Offset);
  }
  std::string target(Loc At, bool Optional) const override {
    if (const Target *T = reloc(At))
      return describe(*T, NOS_X86_64_IMAGE64);
    std::optional<uint64_t> V = value(At);
    if (!V)
      return "（読めない）";
    return *V || !Optional ? "（リロケーションの無い値 " + hex(*V) + "）"
                           : "なし";
  }
  std::optional<Loc> follow(Loc At) const override {
    const Target *T = reloc(At);
    if (!T)
      return std::nullopt;
    nos_symbol S = O.getNOSSymbol(T->Symbol);
    if (!S.section || S.section == NOS_SYMBOL_ABSOLUTE)
      return std::nullopt;
    return Loc{S.section - 1u, S.value + uint64_t(T->Addend)};
  }
  std::string slot(Loc At, StringRef Empty) const override {
    std::optional<Loc> Slot = follow(At);
    if (!Slot)
      return reloc(At) ? target(At, true) : Empty.str();
    std::string Text = "欄 " + target(At, true) + " → ";
    if (const Target *T = reloc(*Slot))
      return Text + describe(*T, NOS_X86_64_ABS64);
    return Text + "（欄にリロケーションが無い）";
  }
};

/// 保たれるレジスターの名前（nos_unwind の saved の順）。
constexpr const char *SavedNames[NOS_UNWIND_SAVED] = {"rbx", "rbp", "r12",
                                                      "r13", "r14", "r15"};

void printFrame(const nos_unwind &U) {
  uint64_t Offset = U.frame & NOS_UNWIND_FRAME_OFFSET;
  outs() << "    F = " << ((U.frame & NOS_UNWIND_FRAME_RBP) ? "rbp" : "rsp")
         << " " << signedHex(Offset);
  if (U.frame & ~(NOS_UNWIND_FRAME_RBP | NOS_UNWIND_FRAME_OFFSET))
    outs() << "（bit 2〜1 が立っている：frame = " << hex(U.frame) << "）";
  outs() << "、保存：";
  bool Any = false;
  for (unsigned I = 0; I != NOS_UNWIND_SAVED; ++I) {
    if (!U.saved[I])
      continue;
    outs() << (Any ? "、" : "") << SavedNames[I] << " [F - "
           << hex(8 * U.saved[I]) << "]";
    if (U.saved[I] < 2 || U.saved[I] > UINT64_MAX / 8)
      outs() << "（番号が 2 以上でない）";
    Any = true;
  }
  if (!Any)
    outs() << "なし";
  outs() << "\n";
}

/// 並びの全体（Count 個、1 個 Size byte）が読める範囲に入るか。入らなければ
/// その旨を書く。
bool checkTable(const UnwindReader &R, Loc At, uint64_t Count, uint64_t Size,
                StringRef What) {
  uint64_t Bytes;
  if (__builtin_mul_overflow(Count, Size, &Bytes) || !R.readable(At, Bytes)) {
    outs() << "      " << What << "の並びが、セクションかイメージの外にある\n";
    return false;
  }
  return true;
}

/// 言語の表を一つ書く。Table は表の場所。
void printLanguage(const UnwindReader &R, Loc Table) {
  using L = nos_unwind_language;
  if (!R.readable(Table, sizeof(L))) {
    outs() << "    言語の表が、セクションかイメージの外にある\n";
    return;
  }
  auto Field = [&](size_t Off) { return R.value(Table + Off).value_or(0); };
  outs() << "    言語の表：handler " << R.slot(Table + offsetof(L, handler), "なし")
         << "\n";
  uint64_t Sites = Field(offsetof(L, site_count));
  uint64_t Actions = Field(offsetof(L, action_count));
  uint64_t Types = Field(offsetof(L, type_count));
  outs() << "      場所 " << Sites << "、動作 " << Actions << "、型 " << Types
         << "\n";

  auto Count = [&](Loc At) { return R.value(At).value_or(0); };
  std::optional<Loc> S = R.follow(Table + offsetof(L, sites));
  if (Sites && !S)
    outs() << "      場所の並び：" << R.target(Table + offsetof(L, sites), true)
           << "（読めない）\n";
  else if (S && checkTable(R, *S, Sites, sizeof(nos_unwind_site), "場所"))
    for (uint64_t I = 0; I < Sites; I++) {
      Loc At = *S + I * sizeof(nos_unwind_site);
      using T = nos_unwind_site;
      uint64_t Action = Count(At + offsetof(T, action));
      outs() << "      場所 " << I << "："
             << R.target(At + offsetof(T, start), false) << " から "
             << hex(Count(At + offsetof(T, length))) << " byte → 着地 "
             << R.target(At + offsetof(T, landing), true) << "、動作 "
             << (Action ? std::to_string(Action) : std::string("片付けだけ"))
             << "\n";
    }

  std::optional<Loc> A = R.follow(Table + offsetof(L, actions));
  if (Actions && !A)
    outs() << "      動作の並び："
           << R.target(Table + offsetof(L, actions), true) << "（読めない）\n";
  else if (A && checkTable(R, *A, Actions, sizeof(nos_unwind_action), "動作"))
    for (uint64_t I = 0; I < Actions; I++) {
      Loc At = *A + I * sizeof(nos_unwind_action);
      uint64_t Type = Count(At + offsetof(nos_unwind_action, type));
      uint64_t Next = Count(At + offsetof(nos_unwind_action, next));
      outs() << "      動作 " << I + 1 << "："
             << (Type ? "型 " + std::to_string(Type) + " を捕まえる"
                      : std::string("片付け"))
             << "、次 " << (Next ? std::to_string(Next) : std::string("なし"))
             << "\n";
    }

  std::optional<Loc> T = R.follow(Table + offsetof(L, types));
  if (Types && !T)
    outs() << "      型の並び：" << R.target(Table + offsetof(L, types), true)
           << "（読めない）\n";
  else if (T && checkTable(R, *T, Types, sizeof(uint64_t), "型"))
    for (uint64_t I = 0; I < Types; I++)
      outs() << "      型 " << I + 1 << "：" << R.slot(*T + 8 * I, "どの型も")
             << "\n";
}

/// 記録の並びを書く。Records は並びの場所、Count は記録の数。
void printRecords(const UnwindReader &R, Loc Records, uint64_t Count) {
  if (!checkTable(R, Records, Count, sizeof(nos_unwind), "記録"))
    return;
  std::set<std::pair<uint64_t, uint64_t>> Tables;
  for (uint64_t I = 0; I < Count; I++) {
    Loc At = Records + I * sizeof(nos_unwind);
    nos_unwind U = {};
    U.length = R.value(At + offsetof(nos_unwind, length)).value_or(0);
    U.frame = R.value(At + offsetof(nos_unwind, frame)).value_or(0);
    for (unsigned K = 0; K != NOS_UNWIND_SAVED; ++K)
      U.saved[K] =
          R.value(At + offsetof(nos_unwind, saved) + 8 * K).value_or(0);
    outs() << "  記録 " << I << "：" << R.target(At + offsetof(nos_unwind, start), false)
           << " から " << hex(U.length) << " byte\n";
    printFrame(U);
    Loc LanguageField = At + offsetof(nos_unwind, language);
    std::optional<Loc> Table = R.follow(LanguageField);
    if (!Table) {
      outs() << "    言語の表：" << R.target(LanguageField, true) << "\n";
      continue;
    }
    if (!Tables.insert({Table->Space, Table->Offset}).second) {
      outs() << "    言語の表：" << R.target(LanguageField, true)
             << "（前に書いた）\n";
      continue;
    }
    printLanguage(R, *Table);
  }
}

} // namespace

void objdump::printNOSUnwindInfo(const NOSObjectFileBase *Obj) {
  if (const auto *Image = dyn_cast<NOSImageFile>(Obj)) {
    const nos_image &H = Image->getNOSHeader();
    outs() << "巻き戻しの記録：" << hex(H.unwind.address) << " から "
           << H.unwind.bytes << " byte（" << H.unwind.bytes / sizeof(nos_unwind)
           << " 個）\n";
    if (H.unwind.bytes % sizeof(nos_unwind))
      outs() << "  大きさが記録（" << sizeof(nos_unwind) << " byte）の倍数でない\n";
    printRecords(ImageUnwindReader(*Image), Loc{0, H.unwind.address},
                 H.unwind.bytes / sizeof(nos_unwind));
    return;
  }
  const auto &Object = cast<NOSObjectFile>(*Obj);
  ObjectUnwindReader R(Object);
  for (uint32_t I = 0; I < Object.getNumberOfNOSSections(); I++) {
    nos_section S = Object.getNOSSection(I);
    if (S.role != NOS_ROLE_UNWIND)
      continue;
    outs() << "セクション " << Object.getNOSSectionName(I) << "（親 "
           << (S.parent ? Object.getNOSSectionName(S.parent - 1)
                        : StringRef("なし"))
           << "）：" << S.bytes / sizeof(nos_unwind) << " 個\n";
    if (S.bytes % sizeof(nos_unwind))
      outs() << "  大きさが記録（" << sizeof(nos_unwind) << " byte）の倍数でない\n";
    printRecords(R, Loc{I, 0}, S.bytes / sizeof(nos_unwind));
  }
}
