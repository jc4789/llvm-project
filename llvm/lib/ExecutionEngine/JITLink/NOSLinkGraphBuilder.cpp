//===------ NOSLinkGraphBuilder.cpp - .NOBJ LinkGraph builder -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "NOSLinkGraphBuilder.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/Twine.h"
#include "llvm/ExecutionEngine/JITLink/NOS.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/MathExtras.h"
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <limits>
#include <vector>

#define DEBUG_TYPE "jitlink"

using namespace llvm;
using namespace llvm::jitlink;
using namespace llvm::object;
using support::endian::read64le;
using support::endian::write32le;
using support::endian::write64le;

namespace {

constexpr StringRef CodeSectionName = "$__NOS_CODE";
constexpr StringRef ConstantSectionName = "$__NOS_CONSTANT";
constexpr StringRef DataSectionName = "$__NOS_DATA";
constexpr StringRef ZeroSectionName = "$__NOS_ZERO";

/// テンプレートのブロックの頭：全体の大きさと揃えの 2 語。後ろに初めの値が続く。
constexpr uint64_t TemplateHeadBytes = 16;

/// jitlink::Block は揃えを 2 の冪の指数（5 bit）で持つ。
constexpr uint64_t MaxBlockAlign = uint64_t(1) << 31;

enum class Placement {
  Section,        // 種類のセクションのブロック
  ThreadTemplate, // スレッドごとのデータのテンプレートの中（docs/nos.md の 3.6）
  Unwind,         // 巻き戻しの記録：n_code_install の表の項になる
  Unloaded,       // 添付のデータ：マップしない（docs/nos.md の 3.9）
};

struct ChunkPlacement {
  uint64_t Kind;
  Placement Place;
  StringRef Section;
  orc::MemProt Prot;
};

/// 塊の種類ごとの置き場（docs/nos.md の 5.1）。中身を持つか 0 で始まるかは、読み手の塊の決まりが持つ。
const ChunkPlacement ChunkPlacements[] = {
    {NOS_CHUNK_CODE, Placement::Section, CodeSectionName,
     orc::MemProt::Read | orc::MemProt::Exec},
    {NOS_CHUNK_CONSTANT, Placement::Section, ConstantSectionName,
     orc::MemProt::Read},
    {NOS_CHUNK_DATA, Placement::Section, DataSectionName,
     orc::MemProt::Read | orc::MemProt::Write},
    {NOS_CHUNK_ZERO, Placement::Section, ZeroSectionName,
     orc::MemProt::Read | orc::MemProt::Write},
    {NOS_CHUNK_THREAD_DATA, Placement::ThreadTemplate, StringRef(),
     orc::MemProt::None},
    {NOS_CHUNK_THREAD_ZERO, Placement::ThreadTemplate, StringRef(),
     orc::MemProt::None},
    {NOS_CHUNK_UNWIND, Placement::Unwind, StringRef(), orc::MemProt::None},
    {NOS_CHUNK_ATTACHED, Placement::Unloaded, StringRef(), orc::MemProt::None},
};

const ChunkPlacement *placementOf(uint64_t Kind) {
  for (const ChunkPlacement &P : ChunkPlacements)
    if (P.Kind == Kind)
      return &P;
  return nullptr;
}

/// JIT のコードが持てる表の塊（docs/nos.md の 5.1）。CONSTRUCTORS は読み込みで走らせる（NOSPlatform）。DESTRUCTORS と
/// THREAD_DESTRUCTORS は、コードが項の番地を指すので置くが、走らせない：破棄子の項を記録できるのは、イメージの表の中の
/// 項だけである（docs/nocturne-native-abi.md の §5）。ここに無い表（THREAD_CONSTRUCTORS、LANGUAGES、DRIVER、DRIVER_RULES、
/// KERNEL）を持つオブジェクトは断る。
struct TableChunkRule {
  uint64_t Table;
  StringRef Section;
};

const TableChunkRule TableChunkRules[] = {
    {NOS_TABLE_CONSTRUCTORS, NOSConstructorsSectionName},
    {NOS_TABLE_DESTRUCTORS, ConstantSectionName},
    {NOS_TABLE_THREAD_DESTRUCTORS, ConstantSectionName},
};

const TableChunkRule *tableRuleOf(uint64_t Table) {
  for (const TableChunkRule &R : TableChunkRules)
    if (R.Table == Table)
      return &R;
  return nullptr;
}

/// 書き換えの相手の決まり。
enum class Operand {
  Address,         // 相手の番地。インポートは語を通るので断る（docs/nos.md の 5.3）
  AddressOrImport, // 相手の番地。インポートも結ぶ（ABSOLUTE64 の語、RELATIVE64 の vtable の項）
  Thread,          // 相手の、スレッドごとのデータの中の位置 T(S)
  Word,            // 相手の番地を持つ語 W(S)：インポートの語か道の語
  ThreadIndex,     // 自分の thread_index の語 I
};

struct RelocationRule {
  uint64_t Kind;
  Operand Of;
  NOSFormula Form; // Thread では使わない（値はグラフを作る時に決まる）
};

/// JIT が結ぶ書き換えの種類（docs/nos.md の 5.4）。THREAD_DIRECT32 はプログラムのスレッドの区画の中の位置で、JIT では
/// 誤りなので、ここに無い。幅は読み手の書き換えの決まりが持つ。
constexpr RelocationRule RelocationRules[] = {
    {NOS_RELOC_ABSOLUTE64, Operand::AddressOrImport, NOSAbsolute64},
    {NOS_RELOC_RELATIVE32, Operand::Address, NOSRelative32},
    {NOS_RELOC_IMAGE64, Operand::Address, NOSImage64},
    {NOS_RELOC_THREAD32, Operand::Thread, NOSFormulaCount},
    {NOS_RELOC_THREAD64, Operand::Thread, NOSFormulaCount},
    {NOS_RELOC_WORD_RELATIVE32, Operand::Word, NOSRelative32},
    {NOS_RELOC_THREAD_INDEX_RELATIVE32, Operand::ThreadIndex, NOSRelative32},
    {NOS_RELOC_RELATIVE64, Operand::AddressOrImport, NOSRelative64},
};

const RelocationRule *relocationRuleOf(uint64_t Kind) {
  for (const RelocationRule &R : RelocationRules)
    if (R.Kind == Kind)
      return &R;
  return nullptr;
}

bool hasContent(const nos_chunk &C) {
  return nos_rule_chunk(C.kind)->flags & NOS_CHUNK_RULE_CONTENT;
}

constexpr char ZeroWord[8] = {};

/// グラフの対象：形式は .NOS で、Triple の OS ごとの既定の形式に頼らない。
Triple graphTriple(Triple::ArchType Arch) {
  Triple T(Triple::getArchTypeName(Arch), "unknown", "nocturne");
  T.setObjectFormat(Triple::NOS);
  return T;
}

class Builder {
public:
  Builder(const NOSFile &File, MemoryBufferRef Buffer,
          std::shared_ptr<orc::SymbolStringPool> SSP,
          const NOSArchitecture &Arch)
      : File(File), Buffer(Buffer), Arch(Arch),
        G(std::make_unique<LinkGraph>(
            Buffer.getBufferIdentifier().str(), std::move(SSP),
            graphTriple(Arch.Arch),
            SubtargetFeatures(), Arch.EdgeKindName)),
        Chunks(File.table<nos_chunk>(NOS_TABLE_CHUNKS)),
        Symbols(File.table<nos_symbol>(NOS_TABLE_SYMBOLS)),
        SavedWords(getNOSUnwindSavedNames(File.architectureName(0)).size()) {}

  Expected<std::unique_ptr<LinkGraph>> build() {
    if (Error E = buildChunks())
      return std::move(E);
    if (Error E = buildSymbols())
      return std::move(E);
    if (Error E = buildPaths())
      return std::move(E);
    if (Error E = buildRelocations())
      return std::move(E);
    return std::move(G);
  }

private:
  Error fail(const Twine &What) const {
    return make_error<JITLinkError>(Twine(G->getName()) + "：" + What);
  }

  StringRef nameOf(uint64_t Symbol) const {
    const nos_symbol &Y = Symbols[Symbol];
    return File.text(Y.name, Y.name_bytes);
  }

  Section &section(StringRef Name, orc::MemProt Prot,
                   orc::MemLifetime Life = orc::MemLifetime::Standard) {
    if (Section *S = G->findSectionByName(Name))
      return *S;
    Section &S = G->createSection(Name, Prot);
    S.setMemLifetime(Life);
    return S;
  }

  /// セクションの中の、オブジェクトの並びのとおりの仮の番地。並べ方（BasicLayout）は番地の順に置くので、表の塊の項は
  /// オブジェクトの並びのまま続く。
  orc::ExecutorAddr place(Section &S, uint64_t Bytes, uint64_t Align) {
    uint64_t &Next = NextAddress[&S];
    uint64_t At = alignTo(Next, Align);
    Next = At + Bytes;
    return orc::ExecutorAddr(At);
  }

  Error buildChunks();
  Error buildThreadTemplate(ArrayRef<uint64_t> ThreadChunks);
  Error buildSymbols();
  Error buildPaths();
  Error buildRelocations();
  Error relocate(Block &B, uint64_t Base, const nos_relocation &R);
  Error buildUnwind(uint64_t Chunk);
  Expected<Symbol &> recordTarget(uint64_t Chunk, const nos_relocation &R);
  Expected<Symbol &> word(uint64_t Symbol);
  Symbol &threadIndex();
  Symbol &frameDesc(ArrayRef<uint64_t> Words);

  const NOSFile &File;
  MemoryBufferRef Buffer;
  const NOSArchitecture &Arch;
  std::unique_ptr<LinkGraph> G;
  NOSSpan<nos_chunk> Chunks;
  NOSSpan<nos_symbol> Symbols;
  /// 巻き戻しの記録の保たれるレジスターの語の数（アーキテクチャーの ABI が決める：object::getNOSUnwindSavedNames）。
  const uint64_t SavedWords;

  std::vector<Block *> ChunkBlocks;   // 塊の中身のブロック（無ければ nullptr）
  std::vector<uint64_t> ChunkOffsets; // テンプレートの塊の、テンプレートの中の位置
  std::vector<Symbol *> GraphSymbols; // シンボルの添字のグラフのシンボル（無ければ nullptr）
  DenseMap<uint64_t, uint64_t> ThreadPositions; // スレッドごとのデータのシンボルの T(S)
  DenseSet<Symbol *> Imports;
  DenseSet<uint64_t> PathBases;
  DenseMap<Symbol *, Symbol *> Words;
  DenseMap<Section *, uint64_t> NextAddress;
  StringMap<Symbol *> FrameDescs;
  Block *Template = nullptr;
  Symbol *ThreadIndex = nullptr;
};

Error Builder::buildChunks() {
  ChunkBlocks.assign(Chunks.size(), nullptr);
  ChunkOffsets.assign(Chunks.size(), 0);
  SmallVector<uint64_t, 8> ThreadChunks;
  for (uint64_t I = 0; I < Chunks.size(); ++I) {
    const nos_chunk &C = Chunks[I];
    const ChunkPlacement *P = placementOf(C.kind);
    if (!P)
      return fail("塊 " + Twine(I) + " の種類 " + getNOSChunkKindName(C.kind) +
                  " を JIT は置けない");
    if (C.align > MaxBlockAlign)
      return fail("塊 " + Twine(I) + " の揃え " + Twine(C.align) +
                  " は JITLink のブロックの揃えの上限 " + Twine(MaxBlockAlign) +
                  " を超える");
    if (P->Place == Placement::ThreadTemplate)
      ThreadChunks.push_back(I);
    if (P->Place != Placement::Section)
      continue;

    StringRef SectionName = P->Section;
    if (C.table) {
      const TableChunkRule *T = tableRuleOf(C.table);
      if (!T)
        return fail("塊 " + Twine(I) + " は表 " + getNOSTableKindName(C.table) +
                    " の塊で、JIT のコードはこの表を持てない");
      uint64_t Known = nos_rule_table(C.table)->entry_bytes;
      if (C.entry_bytes != Known)
        return fail("表の塊 " + Twine(I) + " の項の大きさ " +
                    Twine(C.entry_bytes) + " は、表 " +
                    getNOSTableKindName(C.table) + " の項の大きさ " +
                    Twine(Known) + " と違う");
      SectionName = T->Section;
    }

    Section &S = section(SectionName, P->Prot);
    orc::ExecutorAddr At = place(S, C.bytes, C.align);
    Block &B =
        hasContent(C)
            ? G->createContentBlock(
                  S,
                  ArrayRef<char>(Buffer.getBufferStart() + C.data_offset,
                                 C.bytes),
                  At, C.align, 0)
            : G->createZeroFillBlock(S, C.bytes, At, C.align, 0);
    ChunkBlocks[I] = &B;
    // 翻訳単位が残る時に残る塊（docs/nos.md の 5.1）。JIT に渡したオブジェクトの翻訳単位は全部残る。
    if (C.table || (C.flags & NOS_CHUNK_KEEP))
      G->addAnonymousSymbol(B, 0, C.bytes, /*IsCallable=*/false,
                            /*IsLive=*/true);
  }
  return buildThreadTemplate(ThreadChunks);
}

/// テンプレート（docs/nos.md の 3.6）：初めの値を持つ塊を前に、0 で始まる塊を後ろに並べる。実行側の記憶には置かず
/// （NoAlloc）、実行側のプロセスへ写すのは土台（NOSPlatform）である。
Error Builder::buildThreadTemplate(ArrayRef<uint64_t> ThreadChunks) {
  if (ThreadChunks.empty())
    return Error::success();
  SmallVector<uint64_t, 8> Order(ThreadChunks.begin(), ThreadChunks.end());
  std::stable_partition(Order.begin(), Order.end(),
                        [&](uint64_t I) { return hasContent(Chunks[I]); });

  uint64_t Total = 0, FileBytes = 0, Align = 1;
  for (uint64_t I : Order) {
    const nos_chunk &C = Chunks[I];
    uint64_t At = alignTo(Total, C.align);
    if (At < Total || C.bytes > std::numeric_limits<uint64_t>::max() - At)
      return fail("スレッドごとのデータの大きさが 64 bit を超える");
    ChunkOffsets[I] = At;
    Total = At + C.bytes;
    Align = std::max(Align, C.align);
    if (hasContent(C))
      FileBytes = Total;
  }

  Section &S = section(NOSThreadTemplateSectionName, orc::MemProt::Read,
                       orc::MemLifetime::NoAlloc);
  Template = &G->createMutableContentBlock(S, TemplateHeadBytes + FileBytes,
                                           orc::ExecutorAddr(), 8, 0);
  char *Content = Template->getAlreadyMutableContent().data();
  write64le(Content, Total);
  write64le(Content + 8, Align);
  for (uint64_t I : Order) {
    const nos_chunk &C = Chunks[I];
    if (!hasContent(C))
      continue;
    std::memcpy(Content + TemplateHeadBytes + ChunkOffsets[I],
                Buffer.getBufferStart() + C.data_offset, C.bytes);
    ChunkBlocks[I] = Template;
  }
  // 書き換えの後の中身を土台が読むので、届く物が無くても残す。
  G->addAnonymousSymbol(*Template, 0, Template->getSize(),
                        /*IsCallable=*/false, /*IsLive=*/true);
  return Error::success();
}

Error Builder::buildSymbols() {
  GraphSymbols.assign(Symbols.size(), nullptr);
  NOSSpan<nos_obj_import> ObjectImports =
      File.table<nos_obj_import>(NOS_TABLE_OBJECT_IMPORTS);

  // 定義の無い名前の ORC の名前。同じ名前への参照は一つのシンボルになり、参照の全部が OPTIONAL の時だけ、無くてよい
  // （docs/nos.md の 3.4）。
  std::vector<orc::SymbolStringPtr> ExternalNames(Symbols.size());
  DenseMap<orc::SymbolStringPtr, bool> AllOptional;
  for (uint64_t I = 0; I < Symbols.size(); ++I) {
    const nos_symbol &Y = Symbols[I];
    if (Y.flags & NOS_SYM_DEFINED)
      continue;
    bool Optional = false;
    if (Y.flags & NOS_SYM_IMPORT) {
      const nos_obj_import &M = ObjectImports[Y.import_index];
      ExternalNames[I] = G->intern(getNOSImportName(
          File.text(M.library, M.library_bytes), nameOf(I),
          File.shapeBytes(Y.shape, Y.shape_bytes)));
      Optional = M.flags & NOS_IMPORT_OPTIONAL;
    } else {
      ExternalNames[I] = G->intern(nameOf(I));
    }
    auto [It, New] = AllOptional.try_emplace(ExternalNames[I], Optional);
    if (!New)
      It->second = It->second && Optional;
  }

  DenseMap<orc::SymbolStringPtr, Symbol *> Externals;
  StringMap<uint64_t> Defined; // 範囲 IMAGE の定義の名前と、そのシンボルの添字
  for (uint64_t I = 0; I < Symbols.size(); ++I) {
    const nos_symbol &Y = Symbols[I];
    if (!(Y.flags & NOS_SYM_DEFINED)) {
      Symbol *&S = Externals[ExternalNames[I]];
      if (!S) {
        S = &G->addExternalSymbol(ExternalNames[I], 0,
                                  AllOptional.lookup(ExternalNames[I]));
        if (Y.flags & NOS_SYM_IMPORT)
          Imports.insert(S);
      }
      GraphSymbols[I] = S;
      continue;
    }
    if (Y.flags & NOS_SYM_THREAD) {
      ThreadPositions[I] = ChunkOffsets[Y.chunk] + Y.offset;
      continue;
    }
    Block *B = ChunkBlocks[Y.chunk];
    if (!B)
      continue; // 置かない塊（添付のデータ、巻き戻しの記録）の名前

    Scope S = getNOSSymbolScope(File, Y);
    if (S != Scope::Local) {
      auto [It, New] = Defined.try_emplace(nameOf(I), I);
      if (!New) {
        // 同じ (name, shape) の REPEATABLE の定義は、一つを残す（docs/nos.md の 5.2）。
        const nos_symbol &First = Symbols[It->second];
        if (!(Y.flags & First.flags & NOS_SYM_REPEATABLE) ||
            File.key(&Y) != File.key(&First))
          return fail("名前 " + nameOf(I) + " の定義が二つある");
        GraphSymbols[I] = GraphSymbols[It->second];
        continue;
      }
    }
    GraphSymbols[I] = &G->addDefinedSymbol(
        *B, Y.offset, nameOf(I), Y.size,
        (Y.flags & NOS_SYM_REPEATABLE) ? Linkage::Weak : Linkage::Strong, S,
        /*IsCallable=*/Y.flags & NOS_SYM_FUNCTION,
        /*IsLive=*/Chunks[Y.chunk].flags & NOS_CHUNK_KEEP);
  }
  return Error::success();
}

/// 関数の任意の道（docs/nos.md の 3.12）：JIT は道の語を下限の道（基の関数）に結ぶ（docs/fix-nos-plan.md の 4.2）。
Error Builder::buildPaths() {
  for (const nos_obj_path &P :
       File.table<nos_obj_path>(NOS_TABLE_OBJECT_PATHS)) {
    for (uint64_t I : {P.base, P.entry}) {
      const nos_symbol &Y = Symbols[I];
      if (!(Y.flags & NOS_SYM_DEFINED) || !(Y.flags & NOS_SYM_FUNCTION) ||
          !(nos_rule_chunk(Chunks[Y.chunk].kind)->flags &
            NOS_CHUNK_RULE_CODE))
        return fail("関数の任意の道の " + nameOf(I) +
                    " は、このオブジェクトで定義した関数でない");
    }
    PathBases.insert(P.base);
  }
  return Error::success();
}

Error Builder::buildRelocations() {
  for (uint64_t I = 0; I < Chunks.size(); ++I) {
    const nos_chunk &C = Chunks[I];
    if (placementOf(C.kind)->Place == Placement::Unwind) {
      if (Error E = buildUnwind(I))
        return E;
      continue;
    }
    Block *B = ChunkBlocks[I];
    if (!B)
      continue; // 置かない塊の書き換えの項は当てない
    uint64_t Base = B == Template ? TemplateHeadBytes + ChunkOffsets[I] : 0;
    for (const nos_relocation &R : File.chunkRelocations(C))
      if (Error E = relocate(*B, Base, R))
        return E;
  }
  return Error::success();
}

Error Builder::relocate(Block &B, uint64_t Base, const nos_relocation &R) {
  std::string KindName = getNOSRelocationKindName(R.kind);
  const RelocationRule *Rule = relocationRuleOf(R.kind);
  if (!Rule)
    return fail("書き換えの種類 " + KindName + " は JIT のコードでは誤り");
  uint64_t At = Base + R.offset;
  if (At > std::numeric_limits<Edge::OffsetT>::max())
    return fail("書き換えの場所 " + Twine(At) +
                " は JITLink の辺の位置の幅を超える");
  Edge::AddendT Addend = static_cast<Edge::AddendT>(R.addend);
  // スレッドごとのデータの初めの値は、スレッドごとに別の場所へ写るので、場所に依る値を持てない。
  if (&B == Template &&
      (Rule->Form == NOSRelative32 || Rule->Form == NOSRelative64))
    return fail("スレッドごとのデータの初めの値が、場所に依る書き換え " +
                KindName + " を持つ");

  Symbol *Target = nullptr;
  switch (Rule->Of) {
  case Operand::Thread: {
    auto It = ThreadPositions.find(R.symbol);
    if (It == ThreadPositions.end())
      return fail(Twine(KindName) + " の相手 " + nameOf(R.symbol) +
                  " は、このオブジェクトのスレッドごとのデータでない");
    // T(S) + A はグラフを作る時に決まるので、中身に直に書く。
    uint64_t Value = It->second + R.addend;
    char *P = B.getMutableContent(*G).data() + At;
    if (nos_rule_reloc(R.kind)->bytes == sizeof(uint64_t)) {
      write64le(P, Value);
      return Error::success();
    }
    if (!isInt<32>(static_cast<int64_t>(Value)))
      return fail(Twine(KindName) + " の値 " + Twine(static_cast<int64_t>(Value)) +
                  " は符号付きの 32 bit に入らない");
    write32le(P, static_cast<uint32_t>(Value));
    return Error::success();
  }
  case Operand::ThreadIndex:
    Target = &threadIndex();
    break;
  case Operand::Word: {
    Expected<Symbol &> W = word(R.symbol);
    if (!W)
      return W.takeError();
    Target = &*W;
    break;
  }
  case Operand::Address:
  case Operand::AddressOrImport:
    Target = GraphSymbols[R.symbol];
    if (!Target)
      return fail(Twine(KindName) + " の相手 " + nameOf(R.symbol) +
                  (ThreadPositions.count(R.symbol)
                       ? " はスレッドごとのデータで、番地を持たない"
                       : " は、JIT が置かない塊の中にある"));
    if (Rule->Of == Operand::Address && Imports.contains(Target))
      return fail(Twine(KindName) + " の相手 " + nameOf(R.symbol) +
                  " はインポートで、インポートの語を通して指す");
    break;
  }
  B.addEdge(Arch.Edges[Rule->Form], At, *Target, Addend);
  return Error::success();
}

/// 巻き戻しの記録（struct nos_obj_unwind と保たれるレジスターの語）を、n_code_install の表の項にする：unwind の項
/// （struct nos_unwind）と、同じ物をまとめた unwind_descs の項。関数のブロックから項へ、項から戻し方へ KeepAlive の辺を
/// 張るので、残る関数の記録だけが残る。
Error Builder::buildUnwind(uint64_t Chunk) {
  const nos_chunk &C = Chunks[Chunk];
  const uint64_t Head = sizeof(nos_obj_unwind);
  const uint64_t Known = Head + 8 * SavedWords;
  if (C.entry_bytes > Known)
    return fail("巻き戻しの塊 " + Twine(Chunk) + " の項の大きさ " +
                Twine(C.entry_bytes) + " は、知っている大きさ " + Twine(Known) +
                " より大きい");
  if (C.entry_bytes < Head)
    return fail("巻き戻しの塊 " + Twine(Chunk) + " の項の大きさ " +
                Twine(C.entry_bytes) + " は記録の頭より小さい");

  const uint8_t *Data = File.chunkData(C).data();
  NOSSpan<nos_relocation> Relocations = File.chunkRelocations(C);
  auto R = Relocations.begin();
  for (uint64_t At = 0; At < C.bytes; At += C.entry_bytes) {
    const nos_relocation *Start = nullptr, *Scope = nullptr;
    for (; R != Relocations.end() && R->offset < At + C.entry_bytes; ++R) {
      if (R->offset == At + offsetof(nos_obj_unwind, start))
        Start = &*R;
      else if (R->offset == At + offsetof(nos_obj_unwind, scope))
        Scope = &*R;
      else
        return fail("巻き戻しの記録の書き換えの項は start と scope だけに置く"
                    "（塊 " +
                    Twine(Chunk) + " の位置 " + Twine(R->offset) + "）");
    }
    if (!Start)
      return fail("巻き戻しの記録（塊 " + Twine(Chunk) + " の位置 " + Twine(At) +
                  "）の start に書き換えの項が無い");

    Expected<Symbol &> Function = recordTarget(Chunk, *Start);
    if (!Function)
      return Function.takeError();
    if (Function->getBlock().getSection().getName() != CodeSectionName)
      return fail("巻き戻しの記録の start の " + nameOf(Start->symbol) +
                  " はコードの中にない");
    uint64_t Length = read64le(Data + At + offsetof(nos_obj_unwind, length));
    int64_t Begin = static_cast<int64_t>(Function->getOffset()) +
                    static_cast<int64_t>(Start->addend);
    uint64_t BlockBytes = Function->getBlock().getSize();
    if (Length == 0 || Begin < 0 || static_cast<uint64_t>(Begin) > BlockBytes ||
        Length > BlockBytes - static_cast<uint64_t>(Begin))
      return fail("巻き戻しの記録の範囲が、関数 " + nameOf(Start->symbol) +
                  " の塊の中の長さ 0 でない範囲でない");

    Symbol *ScopeSymbol = nullptr;
    if (Scope) {
      Expected<Symbol &> S = recordTarget(Chunk, *Scope);
      if (!S)
        return S.takeError();
      ScopeSymbol = &*S;
    } else if (read64le(Data + At + offsetof(nos_obj_unwind, scope)) != 0) {
      return fail("巻き戻しの記録の scope が、書き換えの項を持たずに 0 でない");
    }

    // 戻し方：frame と、保たれるレジスターの語（短い記録の足りない語は 0）。
    SmallVector<uint64_t, 8> Desc(1 + SavedWords, 0);
    Desc[0] = read64le(Data + At + offsetof(nos_obj_unwind, frame));
    if (Desc[0] & ~(NOS_UNWIND_FRAME_POINTER | NOS_UNWIND_FRAME_OFFSET))
      return fail("巻き戻しの記録の frame が、基準の bit と 8 の倍数の足す数の"
                  "ほかの bit を持つ");
    for (uint64_t W = 0; Head + 8 * W < C.entry_bytes; ++W)
      Desc[1 + W] = read64le(Data + At + Head + 8 * W);

    Section &Rows = section(NOSUnwindSectionName, orc::MemProt::Read);
    Block &Row = G->createMutableContentBlock(
        Rows, sizeof(nos_unwind), place(Rows, sizeof(nos_unwind), 8), 8, 0);
    write64le(Row.getAlreadyMutableContent().data() +
                  offsetof(nos_unwind, length),
              Length);
    Row.addEdge(Arch.Edges[NOSImage64], offsetof(nos_unwind, start), *Function,
                static_cast<Edge::AddendT>(Start->addend));
    if (ScopeSymbol)
      Row.addEdge(Arch.Edges[NOSImage64], offsetof(nos_unwind, scope),
                  *ScopeSymbol, static_cast<Edge::AddendT>(Scope->addend));
    Row.addEdge(Edge::KeepAlive, 0, frameDesc(Desc), 0);
    Symbol &RowSymbol = G->addAnonymousSymbol(Row, 0, sizeof(nos_unwind),
                                              /*IsCallable=*/false,
                                              /*IsLive=*/false);
    Function->getBlock().addEdge(Edge::KeepAlive, 0, RowSymbol, 0);
  }
  return Error::success();
}

/// 巻き戻しの記録の start と scope の相手：このオブジェクトが定義する番地。
Expected<Symbol &> Builder::recordTarget(uint64_t Chunk,
                                         const nos_relocation &R) {
  if (R.kind != NOS_RELOC_IMAGE64 && R.kind != NOS_RELOC_ABSOLUTE64)
    return fail("巻き戻しの記録（塊 " + Twine(Chunk) + "）の書き換えの種類 " +
                getNOSRelocationKindName(R.kind) + " は番地を指さない");
  Symbol *S = GraphSymbols[R.symbol];
  if (!S || !S->isDefined())
    return fail("巻き戻しの記録（塊 " + Twine(Chunk) + "）の相手 " +
                nameOf(R.symbol) + " は、このオブジェクトが置く定義でない");
  return *S;
}

/// W(S)：インポートの語か、道の語（下限の道の番地を持つ）。読み取りだけの 8 byte で、相手ごとに一つ。
Expected<Symbol &> Builder::word(uint64_t Index) {
  Symbol *Target = GraphSymbols[Index];
  if (!Target || !(Imports.contains(Target) || PathBases.contains(Index)))
    return fail("WORD_RELATIVE32 の相手 " + nameOf(Index) +
                " は、インポートでも関数の任意の道の基でもない");
  Symbol *&W = Words[Target];
  if (!W) {
    Section &S = section(NOSWordsSectionName, orc::MemProt::Read);
    Block &B = G->createContentBlock(S, ZeroWord, place(S, 8, 8), 8, 0);
    B.addEdge(Arch.Edges[NOSAbsolute64], 0, *Target, 0);
    W = &G->addAnonymousSymbol(B, 0, 8, /*IsCallable=*/false,
                               /*IsLive=*/false);
  }
  return *W;
}

Symbol &Builder::threadIndex() {
  if (!ThreadIndex) {
    Section &S = section(NOSThreadIndexSectionName, orc::MemProt::Read);
    Block &B = G->createMutableContentBlock(S, 8, place(S, 8, 8), 8, 0);
    ThreadIndex = &G->addAnonymousSymbol(B, 0, 8, /*IsCallable=*/false,
                                         /*IsLive=*/false);
  }
  return *ThreadIndex;
}

Symbol &Builder::frameDesc(ArrayRef<uint64_t> Words) {
  StringRef Key(reinterpret_cast<const char *>(Words.data()),
                Words.size() * sizeof(uint64_t));
  Symbol *&S = FrameDescs[Key];
  if (!S) {
    Section &Descs = section(NOSUnwindDescsSectionName, orc::MemProt::Read);
    uint64_t Bytes = Words.size() * sizeof(uint64_t);
    Block &B = G->createMutableContentBlock(Descs, Bytes,
                                            place(Descs, Bytes, 8), 8, 0);
    char *Content = B.getAlreadyMutableContent().data();
    for (uint64_t W = 0; W < Words.size(); ++W)
      write64le(Content + 8 * W, Words[W]);
    S = &G->addAnonymousSymbol(B, 0, Bytes, /*IsCallable=*/false,
                               /*IsLive=*/false);
  }
  return *S;
}

} // namespace

namespace llvm {
namespace jitlink {

Expected<std::unique_ptr<LinkGraph>>
buildNOSLinkGraph(const NOSFile &File, MemoryBufferRef Buffer,
                  std::shared_ptr<orc::SymbolStringPool> SSP,
                  const NOSArchitecture &Arch) {
  return Builder(File, Buffer, std::move(SSP), Arch).build();
}

Scope getNOSSymbolScope(const NOSFile &File, const nos_symbol &Symbol) {
  if (!(Symbol.flags & NOS_SYM_DEFINED) || Symbol.scope != NOS_SCOPE_IMAGE ||
      (Symbol.flags & NOS_SYM_THREAD))
    return Scope::Local;
  const ChunkPlacement *P =
      placementOf(File.table<nos_chunk>(NOS_TABLE_CHUNKS)[Symbol.chunk].kind);
  return P && P->Place == Placement::Section ? Scope::Default : Scope::Local;
}

bool hasNOSInitializers(const NOSFile &File) {
  return llvm::any_of(File.table<nos_chunk>(NOS_TABLE_CHUNKS),
                      [](const nos_chunk &C) {
                        return C.table == NOS_TABLE_CONSTRUCTORS;
                      });
}

Expected<std::optional<NOSThreadData>> getNOSThreadData(LinkGraph &G) {
  Section *Index = G.findSectionByName(NOSThreadIndexSectionName);
  if (!Index || Index->blocks().empty())
    return std::nullopt;
  NOSThreadData D;
  D.IndexWord = *Index->blocks().begin();
  if (Section *T = G.findSectionByName(NOSThreadTemplateSectionName);
      T && !T->blocks().empty()) {
    ArrayRef<char> Content = (*T->blocks().begin())->getContent();
    if (Content.size() < TemplateHeadBytes)
      return make_error<JITLinkError>(Twine(G.getName()) +
                                      "：テンプレートのブロックが頭より短い");
    D.TotalBytes = read64le(Content.data());
    D.Align = read64le(Content.data() + 8);
    D.Initial = Content.drop_front(TemplateHeadBytes);
  }
  return D;
}

} // end namespace jitlink
} // end namespace llvm
