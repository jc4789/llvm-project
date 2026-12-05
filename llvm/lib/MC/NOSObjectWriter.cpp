//===- lib/MC/NOSObjectWriter.cpp - .NOS Object Writer --------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOBJ の書き手（docs/nos.md の 5 章）。形は common/nos.h、確かめは
// common/nos_read.h の nos_read で、書く前に全体を通す。
//
//===----------------------------------------------------------------------===//

#include "llvm/MC/MCNOSObjectWriter.h"
#include "common/nos_read.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCSectionNOS.h"
#include "llvm/MC/MCSymbolNOS.h"
#include "llvm/MC/MCValue.h"
#include "llvm/Support/raw_ostream.h"
#include <cstring>
#include <map>
#include <optional>
#include <set>

using namespace llvm;

namespace {

/// STRINGS の中身。同じ文字列は一つにする。
class StringPool {
  std::string Data;
  StringMap<uint64_t> Index;

public:
  std::pair<uint64_t, uint64_t> add(StringRef S) {
    if (S.empty())
      return {0, 0};
    auto [It, Inserted] = Index.try_emplace(S, Data.size());
    if (Inserted)
      Data.append(S.begin(), S.end());
    return {It->second, S.size()};
  }
  StringRef bytes() const { return Data; }
};

/// NAMES の中身。機能の名前の集合（byte の昇順で重ならない：3.11）を範囲にし、
/// 同じ集合は同じ範囲にする。
class NamePool {
  StringPool &Strings;
  std::vector<nos_name> Entries;
  std::map<std::vector<std::string>, uint64_t> Ranges;

public:
  explicit NamePool(StringPool &Strings) : Strings(Strings) {}

  /// Names は昇順で重ならない。
  std::pair<uint64_t, uint64_t> add(ArrayRef<StringRef> Names) {
    if (Names.empty())
      return {0, 0};
    std::vector<std::string> Key(Names.begin(), Names.end());
    auto [It, Inserted] = Ranges.try_emplace(std::move(Key), Entries.size());
    if (Inserted)
      for (StringRef Name : Names) {
        auto [Offset, Bytes] = Strings.add(Name);
        Entries.push_back({Offset, Bytes});
      }
    return {It->second, Names.size()};
  }
  ArrayRef<nos_name> entries() const { return Entries; }
};

/// 名前の並びを、byte の昇順で重ならない集合にする。
void sortNames(SmallVectorImpl<StringRef> &Names) {
  llvm::sort(Names);
  Names.erase(llvm::unique(Names), Names.end());
}

/// 条件（docs/nos.md の 5.3）：`,` で区切った機能の名前、`cpu:<型>`、
/// `tune:<調律>`。調律はファイルに入らない。
struct Condition {
  SmallVector<StringRef, 8> Features;
  SmallVector<StringRef, 2> Cpus;
  bool Tune = false;
};

std::optional<Condition> parseCondition(StringRef Text, std::string &Error) {
  Condition C;
  SmallVector<StringRef, 8> Items;
  Text.split(Items, ',');
  for (StringRef Item : Items) {
    StringRef Name = Item;
    bool Cpu = Name.consume_front("cpu:");
    bool Tune = !Cpu && Name.consume_front("tune:");
    if (!nos_machine_name_valid(reinterpret_cast<const uint8_t *>(Name.data()),
                                Name.size())) {
      Error = "条件の項「" + Item.str() +
              "」が、名前の決まり（docs/nos.md の 3.11）に合わない";
      return std::nullopt;
    }
    if (Cpu)
      C.Cpus.push_back(Name);
    else if (Tune)
      C.Tune = true;
    else
      C.Features.push_back(Name);
  }
  sortNames(C.Features);
  sortNames(C.Cpus);
  return C;
}

/// 先頭が 8 byte に揃った記憶の上のファイル（読み手は揃った記憶を読む：9 章）。
class FileImage {
  std::vector<uint64_t> Words;
  uint64_t Size = 0;

public:
  /// Bytes（nullptr は 0）を 8 byte に揃えた位置に置き、その位置を返す。
  uint64_t append(const void *Bytes, uint64_t Count) {
    uint64_t Position = alignTo(Size, 8);
    Size = Position + Count;
    Words.resize(alignTo(Size, 8) / 8);
    if (Bytes && Count)
      std::memcpy(reinterpret_cast<char *>(Words.data()) + Position, Bytes,
                  Count);
    return Position;
  }
  void write(uint64_t Position, const void *Bytes, uint64_t Count) {
    std::memcpy(reinterpret_cast<char *>(Words.data()) + Position, Bytes, Count);
  }
  const void *data() const { return Words.data(); }
  uint64_t size() const { return Size; }
};

template <typename T> StringRef asBytes(ArrayRef<T> Entries) {
  return StringRef(reinterpret_cast<const char *>(Entries.data()),
                   Entries.size() * sizeof(T));
}

} // end anonymous namespace

NOSObjectWriter::NOSObjectWriter(
    std::unique_ptr<MCNOSObjectTargetWriter> TargetWriter,
    raw_pwrite_stream &OS)
    : TargetWriter(std::move(TargetWriter)), OS(OS) {}

NOSObjectWriter::~NOSObjectWriter() = default;

void NOSObjectWriter::setAssembler(MCAssembler *A) {
  MCObjectWriter::setAssembler(A);
  TargetWriter->setAssembler(A);
}

void NOSObjectWriter::reset() {
  Relocations.clear();
  Features.clear();
  Paths.clear();
  DebugFunctions.clear();
  DebugInlines.clear();
  DebugLines.clear();
  BranchTargets = false;
  MCObjectWriter::reset();
}

void NOSObjectWriter::addInstruction(const MCSectionNOS &Sec,
                                     const MCInst &Inst) {
  SmallVector<StringRef, 4> Names;
  TargetWriter->addInstructionFeatures(Inst, Names);
  if (Names.empty())
    return;
  auto &Set = Features[&Sec];
  for (StringRef Name : Names)
    Set.insert(Name);
}

void NOSObjectWriter::addPath(const MCSymbol *Base, const MCSymbol *Path,
                              StringRef Condition, SMLoc Loc) {
  Paths.push_back({static_cast<const MCSymbolNOS *>(Base),
                   static_cast<const MCSymbolNOS *>(Path), Condition.str(),
                   Loc});
}

void NOSObjectWriter::addDebugFunction(const MCSymbol *Function,
                                       const MCSymbol *End, StringRef Name) {
  DebugFunctions.push_back({Function, End, Name.str()});
}

void NOSObjectWriter::addDebugInline(uint64_t Index, StringRef Name,
                                     StringRef File, uint64_t Line,
                                     uint64_t Column, uint64_t Parent) {
  // 外側の展開は前の項（docs/nos.md の 10 章）。
  if (Index != DebugInlines.size() ||
      (Parent != NOS_NO_INDEX && Parent >= Index)) {
    getContext().reportError(SMLoc(), "展開の項 " + Twine(Index) +
                                          "：番号は 0 から順で、外側の展開は"
                                          "前の項");
    return;
  }
  DebugInlines.push_back({Name.str(), File.str(), Line, Column, Parent});
}

void NOSObjectWriter::addDebugLine(const MCSymbol *Function,
                                   const MCSymbol *Label, StringRef File,
                                   uint64_t Line, uint64_t Column,
                                   uint64_t Inlined) {
  DebugLines.push_back({Function, Label, File.str(), Line, Column, Inlined});
}

void NOSObjectWriter::recordRelocation(const MCFragment &F,
                                       const MCFixup &Fixup, MCValue Target,
                                       uint64_t &FixedValue) {
  MCContext &Ctx = getContext();
  const auto &Sec = static_cast<const MCSectionNOS &>(*F.getParent());
  uint64_t Offset = Asm->getFragmentOffset(F) + Fixup.getOffset();
  // pc 相対の項の加数は、場所から命令の終わりまでの差を含む（5.4）。X86 では
  // X86MCCodeEmitter と X86AsmBackend::evaluateFixup がそれを入れている。
  int64_t Addend = Target.getConstant();
  bool IsPCRel = Fixup.isPCRel();

  // A - B は、B が書き換えの場所と同じ塊の中にある時だけ、A + 加数 - P で書ける。
  if (const MCSymbol *Sub = Target.getSubSym()) {
    if (IsPCRel || !Sub->isInSection() || &Sub->getSection() != &Sec) {
      Ctx.reportError(Fixup.getLoc(),
                      "引く名前は、書き換えの場所と同じ塊の中の名前に限る");
      return;
    }
    Addend += static_cast<int64_t>(Offset) -
              static_cast<int64_t>(Asm->getSymbolOffset(*Sub));
    IsPCRel = true;
  }

  uint64_t Kind = TargetWriter->getRelocKind(Fixup, Target, IsPCRel);
  if (!Kind)
    return;

  const MCSymbolNOS *Symbol = nullptr;
  if (!(nos_rule_reloc(Kind)->flags & NOS_RELOC_RULE_NO_SYMBOL)) {
    const MCSymbol *S = Target.getAddSym();
    if (!S) {
      Ctx.reportError(Fixup.getLoc(), "書き換えの相手の名前が無い");
      return;
    }
    while (S->isVariable()) {
      MCValue V;
      if (!S->getVariableValue()->evaluateAsRelocatable(V, Asm) ||
          !V.getAddSym() || V.getSubSym() || V.getSpecifier()) {
        Ctx.reportError(Fixup.getLoc(), "名前「" + S->getName() +
                                            "」の値を、名前と加数で書けない");
        return;
      }
      Addend += V.getConstant();
      S = V.getAddSym();
    }
    // 一時の名前は、その塊の先頭の名前からの位置にする。
    if (S->isTemporary()) {
      if (!S->isInSection()) {
        Ctx.reportError(Fixup.getLoc(),
                        "一時の名前「" + S->getName() + "」に定義が無い");
        return;
      }
      Addend += static_cast<int64_t>(Asm->getSymbolOffset(*S));
      S = S->getSection().getBeginSymbol();
    }
    Symbol = static_cast<const MCSymbolNOS *>(S);
    Symbol->setUsedInReloc();
    Asm->registerSymbol(*Symbol);
  }

  Relocations[&Sec].push_back({Offset, Symbol, Kind, Addend});
  FixedValue = 0;
}

uint64_t NOSObjectWriter::writeObject() {
  MCContext &Ctx = getContext();
  bool Failed = false;
  auto fail = [&](const Twine &Message) {
    Ctx.reportError(SMLoc(), Message);
    Failed = true;
  };

  // ---- 塊（5.1） ----
  struct Chunk {
    const MCSectionNOS *Sec;
    nos_chunk Out{};
    SmallVector<StringRef, 8> Features;
  };
  std::vector<Chunk> Chunks;
  DenseMap<const MCSectionNOS *, uint64_t> ChunkIndex;

  auto definedIn = [](const MCSymbol &S) -> const MCSectionNOS * {
    return S.isInSection() ? static_cast<const MCSectionNOS *>(&S.getSection())
                           : nullptr;
  };
  // 名前を定義する塊は、中身が空でも出す。
  DenseSet<const MCSectionNOS *> Named;
  for (const MCSymbol &S : Asm->symbols())
    if (const MCSectionNOS *Sec = definedIn(S);
        Sec && !S.isTemporary() && &S != Sec->getBeginSymbol())
      Named.insert(Sec);
  for (const Path &P : Paths)
    for (const MCSymbolNOS *S : {P.Base, P.Entry})
      if (const MCSectionNOS *Sec = definedIn(*S))
        Named.insert(Sec);

  for (MCSection &BaseSec : *Asm) {
    const auto &Sec = static_cast<const MCSectionNOS &>(BaseSec);
    uint64_t Bytes = Asm->getSectionAddressSize(Sec);
    if (Bytes == 0 && !Named.contains(&Sec))
      continue;
    const nos_chunk_rule *Rule = nos_rule_chunk(Sec.getChunkKind());
    Chunk C;
    C.Sec = &Sec;
    C.Out.kind = Sec.getChunkKind();
    C.Out.flags = Sec.getChunkFlags();
    C.Out.align = Sec.getAlign().value();
    C.Out.bytes = Bytes;
    C.Out.table = Sec.getTable();
    if (Rule && (Rule->flags & NOS_CHUNK_RULE_RECORDS))
      C.Out.entry_bytes = Sec.getEntryBytes();
    if (auto It = Features.find(&Sec); It != Features.end()) {
      C.Features.assign(It->second.begin(), It->second.end());
      sortNames(C.Features);
    }
    ChunkIndex[&Sec] = Chunks.size();
    Chunks.push_back(std::move(C));
  }

  auto chunkOf = [&](const MCSymbol &S) -> Chunk * {
    const MCSectionNOS *Sec = definedIn(S);
    if (!Sec)
      return nullptr;
    auto It = ChunkIndex.find(Sec);
    return It == ChunkIndex.end() ? nullptr : &Chunks[It->second];
  };

  // ASSUMED の塊の命令が要る機能は、印の機能の中になければならない（5.1、5.6）。
  auto assume = [&](Chunk &C, const MCSymbol &S, ArrayRef<StringRef> Allowed,
                    StringRef Mark) {
    C.Out.flags |= NOS_CHUNK_ASSUMED;
    for (StringRef Feature : C.Features)
      if (!llvm::binary_search(Allowed, Feature))
        fail("名前「" + S.getName() + "」の命令が要る機能「" + Feature +
             "」が、" + Mark + "の機能に無い");
  };

  // ---- 名前（5.2、5.3） ----
  StringPool Strings;
  std::string Shapes;
  StringMap<uint64_t> ShapeIndex;
  NamePool Names(Strings);
  std::vector<nos_symbol> Symbols;
  std::vector<nos_obj_import> Imports;
  std::map<std::pair<std::string, uint64_t>, uint64_t> ImportIndex;
  DenseMap<const MCSymbolNOS *, uint64_t> SymbolIndex;

  auto addShape = [&](StringRef Shape) -> std::pair<uint64_t, uint64_t> {
    if (Shape.empty())
      return {0, 0};
    auto [It, Inserted] = ShapeIndex.try_emplace(Shape, Shapes.size());
    if (Inserted)
      Shapes.append(Shape.begin(), Shape.end());
    return {It->second, Shape.size()};
  };

  auto isWanted = [&](const MCSymbolNOS &S) {
    if (const MCSectionNOS *Sec = definedIn(S)) {
      if (!ChunkIndex.count(Sec))
        return false;
      if (&S == Sec->getBeginSymbol())
        return S.isUsedInReloc();
      return !S.isTemporary();
    }
    return !S.isTemporary() && (S.isUsedInReloc() || S.isForward());
  };

  auto addSymbol = [&](const MCSymbolNOS &S) {
    if (SymbolIndex.count(&S))
      return;
    Chunk *C = chunkOf(S);
    uint64_t Marks = S.getMarks();
    nos_symbol Y{};
    std::tie(Y.name, Y.name_bytes) = Strings.add(S.getWrittenName());
    std::tie(Y.shape, Y.shape_bytes) = addShape(S.getShape());
    Y.chunk = NOS_NO_INDEX;
    Y.import_index = NOS_NO_INDEX;
    Y.flags = Marks & (NOS_SYM_FUNCTION | NOS_SYM_THREAD);
    if (S.getShape().size() >= sizeof(uint64_t)) {
      uint64_t First;
      std::memcpy(&First, S.getShape().data(), sizeof First);
      if (First == NOS_SHAPE_FN)
        Y.flags |= NOS_SYM_FUNCTION;
    }

    if (C) {
      if (Marks & NOS_SYM_IMPORT)
        fail("名前「" + S.getName() +
             "」は定義を持つので、インポートと転送の印を付けられない");
      Y.scope =
          S.isExternal() || (Marks & (NOS_SYM_EXPORT | NOS_SYM_REPEATABLE))
              ? NOS_SCOPE_IMAGE
              : NOS_SCOPE_LOCAL;
      Y.flags |= NOS_SYM_DEFINED |
                 (Marks & (NOS_SYM_EXPORT | NOS_SYM_GATE | NOS_SYM_REPEATABLE));
      Y.chunk = ChunkIndex[C->Sec];
      Y.offset = Asm->getSymbolOffset(S);
      const nos_chunk_rule *Rule = nos_rule_chunk(C->Out.kind);
      if (Rule && (Rule->flags & NOS_CHUNK_RULE_CODE))
        Y.flags |= NOS_SYM_FUNCTION;
      if (Rule && (Rule->flags & NOS_CHUNK_RULE_THREAD))
        Y.flags |= NOS_SYM_THREAD;
      else
        Y.flags &= ~NOS_SYM_THREAD;
    } else {
      Y.scope = NOS_SCOPE_IMAGE;
      if (Marks & NOS_SYM_REPEATABLE)
        fail("名前「" + S.getName() +
             "」：定義の無い参照を 0 にする仕組み（弱い参照）は .NOS に無い");
      if (Marks & NOS_SYM_GATE)
        fail("名前「" + S.getName() + "」：出入口の印は定義を持つ名前に付ける");
      if ((Marks & NOS_SYM_EXPORT) && !S.isForward())
        fail("名前「" + S.getName() + "」：エクスポートの印の名前に定義が無い");
      if (Marks & NOS_SYM_IMPORT) {
        Y.flags |= Marks & (NOS_SYM_IMPORT | NOS_SYM_EXPORT);
        auto [It, Inserted] = ImportIndex.try_emplace(
            {S.getLibrary().str(), S.getImportFlags()}, Imports.size());
        if (Inserted) {
          nos_obj_import M{};
          std::tie(M.library, M.library_bytes) = Strings.add(S.getLibrary());
          M.flags = S.getImportFlags();
          Imports.push_back(M);
        }
        Y.import_index = It->second;
      }
    }
    SymbolIndex[&S] = Symbols.size();
    Symbols.push_back(Y);
  };

  for (const MCSymbol &Base : Asm->symbols()) {
    const auto &S = static_cast<const MCSymbolNOS &>(Base);
    if (isWanted(S))
      addSymbol(S);
  }
  for (const Path &P : Paths)
    for (const MCSymbolNOS *S : {P.Base, P.Entry})
      if (chunkOf(*S))
        addSymbol(*S);

  // 名前の印が決める塊の性質（5.3）
  for (const MCSymbol &Base : Asm->symbols()) {
    const auto &S = static_cast<const MCSymbolNOS &>(Base);
    Chunk *C = SymbolIndex.count(&S) ? chunkOf(S) : nullptr;
    if (!C)
      continue;
    if (S.isKeep())
      C->Out.flags |= NOS_CHUNK_KEEP;
    if (uint64_t Table = S.getTable()) {
      if (C->Out.table && C->Out.table != Table)
        fail("名前「" + S.getName() + "」の塊は、ほかの表の塊である");
      C->Out.table = Table;
    }
    if (StringRef Text = S.getAssumes(); !Text.empty()) {
      std::string Error;
      std::optional<Condition> Cond = parseCondition(Text, Error);
      if (Cond && (!Cond->Cpus.empty() || Cond->Tune))
        Error = "前提の印には機能の名前だけを並べる";
      if (!Error.empty())
        fail("名前「" + S.getName() + "」の前提の機能：" + Error);
      else
        assume(*C, S, Cond->Features, "前提の印");
    }
  }

  // ---- 関数の任意の道（3.12、5.3） ----
  std::vector<nos_obj_path> ObjPaths;
  for (const Path &P : Paths) {
    Chunk *EntryChunk = chunkOf(*P.Entry);
    if (!chunkOf(*P.Base) || !EntryChunk) {
      Ctx.reportError(P.Loc, "道の基の名前と道の名前は、このオブジェクトで定義"
                             "した名前でなければならない");
      Failed = true;
      continue;
    }
    std::string Error;
    std::optional<Condition> Cond = parseCondition(P.Condition, Error);
    if (!Cond) {
      Ctx.reportError(P.Loc, Error);
      Failed = true;
      continue;
    }
    assume(*EntryChunk, *P.Entry, Cond->Features, "道の条件");
    nos_obj_path Out{};
    Out.base = SymbolIndex[P.Base];
    Out.entry = SymbolIndex[P.Entry];
    std::tie(Out.feature_first, Out.feature_count) = Names.add(Cond->Features);
    // 型を並べた条件は、型ごとに一つの選ぶ物になる（5.3）。
    if (Cond->Cpus.empty())
      ObjPaths.push_back(Out);
    for (StringRef Cpu : Cond->Cpus) {
      std::tie(Out.cpu, Out.cpu_bytes) = Strings.add(Cpu);
      ObjPaths.push_back(Out);
    }
  }

  // 同一性は (name, shape) の組（5.2）。
  {
    std::set<std::pair<std::string, std::string>> Seen;
    for (const MCSymbolNOS *S : make_first_range(SymbolIndex))
      if (!Seen.emplace(S->getWrittenName().str(), S->getShape().str()).second)
        fail("名前「" + S->getWrittenName() + "」と形の同じ名前が二つある");
  }

  // ---- デバッグ情報（10 章） ----
  // 二つの名前が同じ塊にあれば、From から To までの byte 数。
  auto distance = [&](const MCSymbol &From,
                      const MCSymbol &To) -> std::optional<uint64_t> {
    if (!From.isInSection() || !To.isInSection() ||
        &From.getSection() != &To.getSection())
      return std::nullopt;
    uint64_t A = Asm->getSymbolOffset(From), B = Asm->getSymbolOffset(To);
    if (B < A)
      return std::nullopt;
    return B - A;
  };
  auto file = [&](StringRef Path) {
    return Names.add(ArrayRef<StringRef>(Path)).first;
  };
  std::vector<nos_obj_debug_function> DebugFunctionEntries;
  DenseMap<const MCSymbol *, uint64_t> DebugFunctionIndex;
  for (const DebugFunction &F : DebugFunctions) {
    const auto &S = static_cast<const MCSymbolNOS &>(*F.Begin);
    std::optional<uint64_t> Length = distance(*F.Begin, *F.End);
    if (!chunkOf(S) || !Length || *Length == 0 ||
        DebugFunctionIndex.count(F.Begin)) {
      fail("デバッグ情報の関数「" + F.Name +
           "」の範囲が、一つの塊の中の、ほかと重ならない範囲でない");
      continue;
    }
    addSymbol(S);
    nos_obj_debug_function Out{};
    Out.symbol = SymbolIndex[&S];
    Out.length = *Length;
    std::tie(Out.name, Out.name_bytes) = Strings.add(F.Name);
    DebugFunctionIndex[F.Begin] = DebugFunctionEntries.size();
    DebugFunctionEntries.push_back(Out);
  }
  std::vector<nos_debug_inline> DebugInlineEntries;
  for (const DebugInline &I : DebugInlines) {
    nos_debug_inline Out{};
    std::tie(Out.name, Out.name_bytes) = Strings.add(I.Name);
    Out.file = file(I.File);
    Out.line = I.Line;
    Out.column = I.Column;
    Out.parent = I.Parent;
    DebugInlineEntries.push_back(Out);
  }
  std::vector<nos_obj_debug_line> DebugLineEntries;
  for (const DebugLine &L : DebugLines) {
    auto It = DebugFunctionIndex.find(L.Function);
    std::optional<uint64_t> Offset = distance(*L.Function, *L.Label);
    if (It == DebugFunctionIndex.end() || !Offset ||
        *Offset >= DebugFunctionEntries[It->second].length ||
        (L.Inlined != NOS_NO_INDEX && L.Inlined >= DebugInlineEntries.size())) {
      fail("デバッグ情報の行（" + L.File + " の " + Twine(L.Line) +
           " 行）が、デバッグ情報の関数の範囲の中に無い");
      continue;
    }
    nos_obj_debug_line Out{};
    Out.function = It->second;
    Out.offset = *Offset;
    Out.file = file(L.File);
    Out.line = L.Line;
    Out.column = L.Column;
    Out.inlined = L.Inlined;
    // 中身を持たない命令の後の項は、同じ位置の前の項を置き換える。
    if (!DebugLineEntries.empty() &&
        DebugLineEntries.back().function == Out.function &&
        DebugLineEntries.back().offset == Out.offset)
      DebugLineEntries.back() = Out;
    else
      DebugLineEntries.push_back(Out);
  }

  // ---- 塊の項と書き換えの項 ----
  std::vector<nos_relocation> Relocs;
  for (Chunk &C : Chunks) {
    if (C.Out.table) {
      if (C.Out.kind != NOS_CHUNK_CONSTANT)
        fail("表「" + NOS::tableName(C.Out.table) +
             "」の塊は CONSTANT の塊でなければならない");
      C.Out.entry_bytes = nos_rule_table(C.Out.table)->entry_bytes;
    }
    if (C.Out.entry_bytes && C.Out.bytes % C.Out.entry_bytes)
      fail("塊「" + C.Sec->getName() + "」の大きさが、1 項の大きさ " +
           Twine(C.Out.entry_bytes) + " の倍数でない");
    if (C.Out.kind == NOS_CHUNK_ATTACHED)
      std::tie(C.Out.name, C.Out.name_bytes) =
          Strings.add(C.Sec->getAttachedName());
    if (C.Out.kind == NOS_CHUNK_CODE)
      std::tie(C.Out.feature_first, C.Out.feature_count) =
          Names.add(C.Features);

    auto It = Relocations.find(C.Sec);
    if (It == Relocations.end() || It->second.empty())
      continue;
    std::vector<Relocation> &List = It->second;
    llvm::stable_sort(List, [](const Relocation &A, const Relocation &B) {
      return A.Offset < B.Offset;
    });
    C.Out.reloc_first = Relocs.size();
    for (const Relocation &R : List) {
      nos_relocation Out{};
      Out.offset = R.Offset;
      Out.kind = R.Kind;
      Out.addend = static_cast<uint64_t>(R.Addend);
      Out.symbol = NOS_NO_INDEX;
      if (R.Symbol) {
        auto SIt = SymbolIndex.find(R.Symbol);
        if (SIt == SymbolIndex.end()) {
          fail("書き換えの相手「" + R.Symbol->getName() + "」が名前の表に無い");
          continue;
        }
        Out.symbol = SIt->second;
      }
      Relocs.push_back(Out);
    }
    C.Out.reloc_count = Relocs.size() - C.Out.reloc_first;
    if (C.Out.reloc_count == 0)
      C.Out.reloc_first = 0;
  }

  // ---- アーキテクチャー（3.11）：オブジェクトは一つ ----
  nos_architecture Arch{};
  std::tie(Arch.name, Arch.name_bytes) =
      Strings.add(TargetWriter->getArchitectureName());
  Arch.flags = BranchTargets ? NOS_ARCHITECTURE_BRANCH_TARGETS : 0;

  if (Failed)
    return 0;

  // ---- 並べる：頭、表の一覧、表、塊の中身 ----
  std::vector<nos_chunk> ChunkEntries;
  for (const Chunk &C : Chunks)
    ChunkEntries.push_back(C.Out);
  struct TableData {
    uint64_t Kind;
    StringRef Bytes;
  };
  std::vector<TableData> Tables = {
      {NOS_TABLE_STRINGS, Strings.bytes()},
      {NOS_TABLE_SHAPES, Shapes},
      {NOS_TABLE_NAMES, asBytes(Names.entries())},
      {NOS_TABLE_ARCHITECTURES, asBytes(ArrayRef(Arch))},
      {NOS_TABLE_CHUNKS, asBytes(ArrayRef(ChunkEntries))},
      {NOS_TABLE_SYMBOLS, asBytes(ArrayRef(Symbols))},
      {NOS_TABLE_RELOCATIONS, asBytes(ArrayRef(Relocs))},
      {NOS_TABLE_OBJECT_IMPORTS, asBytes(ArrayRef(Imports))},
      {NOS_TABLE_OBJECT_PATHS, asBytes(ArrayRef(ObjPaths))},
      {NOS_TABLE_OBJECT_DEBUG_FUNCTIONS,
       asBytes(ArrayRef(DebugFunctionEntries))},
      {NOS_TABLE_OBJECT_DEBUG_LINES, asBytes(ArrayRef(DebugLineEntries))},
      {NOS_TABLE_DEBUG_INLINES, asBytes(ArrayRef(DebugInlineEntries))},
  };
  llvm::erase_if(Tables, [](const TableData &T) { return T.Bytes.empty(); });
  llvm::sort(Tables, [](const TableData &A, const TableData &B) {
    return A.Kind < B.Kind;
  });

  FileImage File;
  nos_head Head{};
  Head.magic = NOS_MAGIC_U64;
  Head.kind = NOS_KIND_OBJECT;
  Head.head_bytes = sizeof(nos_head);
  Head.table_count = Tables.size();
  Head.table_bytes = sizeof(nos_table);
  File.append(nullptr, sizeof Head);
  Head.tables = File.append(nullptr, Tables.size() * sizeof(nos_table));
  File.write(0, &Head, sizeof Head);

  std::vector<nos_table> List(Tables.size());
  uint64_t ChunkTable = 0;
  for (auto [T, Out] : zip_equal(Tables, List)) {
    const nos_table_rule *Rule = nos_rule_table(T.Kind);
    Out.kind = T.Kind;
    Out.architecture = NOS_NO_INDEX;
    Out.offset = File.append(T.Bytes.data(), T.Bytes.size());
    Out.bytes = T.Bytes.size();
    Out.entry_bytes = Rule->entry_bytes;
    Out.flags = (Rule->flags & NOS_TABLE_RULE_REQUIRED) ? NOS_TABLE_REQUIRED : 0;
    if (T.Kind == NOS_TABLE_CHUNKS)
      ChunkTable = Out.offset;
  }
  File.write(Head.tables, List.data(), List.size() * sizeof(nos_table));

  // 塊の中身の位置は、中身を置いた後で塊の項に書く。
  for (auto [Entry, C] : zip_equal(ChunkEntries, Chunks)) {
    const nos_chunk_rule *Rule = nos_rule_chunk(Entry.kind);
    if (!Rule || !(Rule->flags & NOS_CHUNK_RULE_CONTENT))
      continue;
    SmallString<256> Data;
    raw_svector_ostream Stream(Data);
    Asm->writeSectionData(Stream, C.Sec);
    if (!Data.empty())
      Entry.data_offset = File.append(Data.data(), Data.size());
  }
  if (!ChunkEntries.empty())
    File.write(ChunkTable, ChunkEntries.data(),
               ChunkEntries.size() * sizeof(nos_chunk));

  // ---- 読み手に通す（9 章） ----
  nos_file Checked;
  nos_fault Fault = nos_read(File.data(), File.size(), &Checked);
  if (Fault.status != NOS_OK) {
    std::string Where =
        Fault.table ? "表 " + NOS::tableName(Fault.table) : std::string("頭");
    if (Fault.entry != NOS_NO_INDEX)
      Where += " の項 " + std::to_string(Fault.entry);
    fail(Twine("書いた .NOBJ が読み手に断られた：") +
         nos_status_text(Fault.status) + "（" + Where + "）");
    return 0;
  }

  OS.write(static_cast<const char *>(File.data()), File.size());
  return File.size();
}

std::unique_ptr<MCObjectWriter>
llvm::createNOSObjectWriter(std::unique_ptr<MCNOSObjectTargetWriter> TW,
                            raw_pwrite_stream &OS) {
  return std::make_unique<NOSObjectWriter>(std::move(TW), OS);
}
