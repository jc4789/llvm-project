//===-- NOSDump.cpp - .NOS-specific dumper --------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS（docs/nos.md）の表示。ファイルは NOSFile（common/nos_read.h の nos_read）が確かめた物で、ここは確かめた表を読んで
// 書くだけである。イメージは、一つのアーキテクチャーから見た物（NOSImageFile）ごとに表示する。
//
//===----------------------------------------------------------------------===//

#include "NOSDump.h"
#include "llvm-objdump.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/bit.h"
#include "llvm/Object/NOS.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/raw_ostream.h"
#include <algorithm>
#include <cstddef>
#include <cstring>

using namespace llvm;
using namespace llvm::object;
using namespace llvm::objdump;

namespace {

// 旗の bit の名前（common/nos.h の名前から接頭辞を除いた物）
struct FlagName {
  uint64_t Bit;
  StringLiteral Name;
};
#define NOS_FLAG(Prefix, Name) {Prefix##Name, #Name}
constexpr FlagName TableFlags[] = {NOS_FLAG(NOS_TABLE_, REQUIRED)};
constexpr FlagName ArchitectureFlags[] = {
    NOS_FLAG(NOS_ARCHITECTURE_, BRANCH_TARGETS)};
constexpr FlagName ImportFlags[] = {NOS_FLAG(NOS_IMPORT_, OPTIONAL),
                                    NOS_FLAG(NOS_IMPORT_, RELATIVE)};
constexpr FlagName ExportFlags[] = {NOS_FLAG(NOS_EXPORT_, GATE)};
constexpr FlagName ExportAddressFlags[] = {NOS_FLAG(NOS_EXPORT_ADDRESS_, WORD)};
constexpr FlagName DriverFlags[] = {NOS_FLAG(NOS_DRIVER_, BOOT)};
constexpr FlagName ChunkFlags[] = {NOS_FLAG(NOS_CHUNK_, KEEP),
                                   NOS_FLAG(NOS_CHUNK_, ASSUMED)};
constexpr FlagName SymbolFlags[] = {
    NOS_FLAG(NOS_SYM_, DEFINED),  NOS_FLAG(NOS_SYM_, REPEATABLE),
    NOS_FLAG(NOS_SYM_, EXPORT),   NOS_FLAG(NOS_SYM_, IMPORT),
    NOS_FLAG(NOS_SYM_, FUNCTION), NOS_FLAG(NOS_SYM_, THREAD),
    NOS_FLAG(NOS_SYM_, GATE)};
constexpr FlagName ScopeFlags[] = {NOS_FLAG(NOS_UNWIND_SCOPE_, STOP)};
constexpr FlagName ShapeFlags[] = {NOS_FLAG(NOS_SHAPE_FN_, VARIADIC),
                                   NOS_FLAG(NOS_SHAPE_FN_, UEFI),
                                   NOS_FLAG(NOS_SHAPE_FN_, WIDE)};
#undef NOS_FLAG

// 関数の位置の並びの表（docs/nos.md の 3.7）
struct FunctionTable {
  uint64_t Kind;
  StringLiteral Title;
};
constexpr FunctionTable FunctionTables[] = {
    {NOS_TABLE_CONSTRUCTORS, "構築子"},
    {NOS_TABLE_THREAD_CONSTRUCTORS, "スレッドの構築子"},
    {NOS_TABLE_DESTRUCTORS, "破棄子"},
    {NOS_TABLE_THREAD_DESTRUCTORS, "スレッドの破棄子"},
};

std::string hex(uint64_t Value) {
  return "0x" + utohexstr(Value, /*LowerCase=*/true);
}

std::string flagsText(uint64_t Flags, ArrayRef<FlagName> Names) {
  std::string Text;
  auto Add = [&](StringRef Part) {
    if (!Text.empty())
      Text += ',';
    Text += Part;
  };
  for (const FlagName &F : Names)
    if (Flags & F.Bit) {
      Add(F.Name);
      Flags &= ~F.Bit;
    }
  if (Flags)
    Add(hex(Flags));
  return Text.empty() ? "-" : Text;
}

std::string architectureText(const NOSFile &F, uint64_t Architecture) {
  return Architecture == NOS_NO_INDEX ? std::string("共通")
                                      : F.architectureName(Architecture).str();
}

// 呼び出しの形の印の値一つ（docs/nos.md の 3.5）。*Used に使った語の数を書く
std::string valueText(ArrayRef<uint64_t> Words, uint64_t *Used) {
  const nos_value_rule *Rule = nullptr;
  *Used = nos_shape_value(Words.data(), Words.size(), &Rule);
  if (*Used == 0)
    return "?";
  std::string Text = Rule->name;
  if (Rule->words != 0) {
    Text += '(';
    for (uint64_t I = 0; I < Rule->words; ++I)
      Text += (I ? ", " : "") + utostr(Words[1 + I]);
    Text += ')';
  }
  return Text;
}

// 関数：関数(引数, …) -> 結果 と旗。データ：データ
std::string shapeText(StringRef Bytes) {
  ArrayRef<uint64_t> W(reinterpret_cast<const uint64_t *>(Bytes.data()),
                       Bytes.size() / 8);
  if (W.empty())
    return "形の無い印";
  if (W[0] == NOS_SHAPE_DATA)
    return "データ";
  uint64_t At = 2, Used;
  std::string Result = valueText(W.drop_front(At), &Used);
  if (Used == 0)
    return "?";
  At += Used;
  uint64_t Arguments = W[At++];
  std::string Text = "関数(";
  for (uint64_t I = 0; I < Arguments; ++I) {
    Text += (I ? ", " : "") + valueText(W.drop_front(At), &Used);
    if (Used == 0)
      return "?";
    At += Used;
  }
  Text += ") -> " + Result;
  if (W[1] != 0)
    Text += " " + flagsText(W[1], ShapeFlags);
  return Text;
}

// 道の条件（docs/nos.md の 5.3 の書き方）。条件を持たない道は下限の道
std::string conditionText(const NOSFile &F, uint64_t First, uint64_t Count,
                          uint64_t Cpu, uint64_t CpuBytes) {
  std::string Text = join(F.names(First, Count), ",");
  if (CpuBytes != 0)
    Text += (Text.empty() ? "cpu:" : ",cpu:") + F.text(Cpu, CpuBytes).str();
  return Text.empty() ? std::string("下限") : Text;
}

std::string choiceText(const NOSFile &F, const nos_choice &C) {
  return conditionText(F, C.feature_first, C.feature_count, C.cpu, C.cpu_bytes);
}

// 戻し方（docs/nos.md の 3.8）：基準のレジスターと足す数と、保たれるレジスターの置き場。Frame の後ろに saved の語が
// 続く
std::string frameText(StringRef Architecture, const uint64_t *Frame,
                      uint64_t SavedWords) {
  std::string Text =
      (Frame[0] & NOS_UNWIND_FRAME_POINTER ? "フレームポインター+"
                                           : "スタックポインター+") +
      hex(Frame[0] & NOS_UNWIND_FRAME_OFFSET);
  ArrayRef<StringLiteral> Names = getNOSUnwindSavedNames(Architecture);
  for (uint64_t I = 0; I < SavedWords; ++I) {
    uint64_t Slot = Frame[1 + I];
    if (Slot == 0)
      continue;
    Text += "  ";
    Text += I < Names.size() ? Names[I].str() : "#" + utostr(I);
    Text += " [F-" + utostr(Slot * 8) + "]";
  }
  return Text;
}

// IMPORTS の Import 番目の相手のライブラリーの名前。LIBRARIES の範囲は IMPORTS を並びの順に覆う
// （docs/nos.md の 3.4）
StringRef importLibrary(const NOSImageFile &Image, uint64_t Import) {
  for (const nos_library &L : Image.table<nos_library>(NOS_TABLE_LIBRARIES))
    if (Import - L.import_first < L.import_count)
      return Image.getNOSFile().text(L.name, L.name_bytes);
  return {};
}

// イメージの一つのアーキテクチャーから見た、インポートの語の引き
class ImportWords {
public:
  explicit ImportWords(const NOSImageFile &Image) : Image(Image) {
    NOSSpan<nos_import> Imports = Image.table<nos_import>(NOS_TABLE_IMPORTS);
    for (uint64_t I = 0; I < Imports.size(); ++I)
      ByWord[Imports[I].word] = I;
  }

  /// IMPORTS の添字。語がインポートの語でなければ NOS_NO_INDEX。
  uint64_t find(uint64_t Word) const {
    auto It = ByWord.find(Word);
    return It == ByWord.end() ? NOS_NO_INDEX : It->second;
  }

  std::string text(uint64_t Import) const {
    const NOSFile &F = Image.getNOSFile();
    const nos_import &I = Image.table<nos_import>(NOS_TABLE_IMPORTS)[Import];
    return F.key(&I).Name.str() + "（" + importLibrary(Image, Import).str() +
           "）";
  }

private:
  const NOSImageFile &Image;
  DenseMap<uint64_t, uint64_t> ByWord;
};

// BOUND の中の番地を持つ語（docs/nos.md の 3.8 の matcher と type）：補正の対象の語は同じイメージの番地、ほかは
// インポートの語
std::string wordText(const NOSImageFile &Image, const ImportWords &Imports,
                     uint64_t Word) {
  const NOSFile &F = Image.getNOSFile();
  const nos_region *G =
      nos_region_find(&F.raw(), Image.getArchitectureIndex(), Word, 8);
  if (G && nos_word_relocated(&F.raw(), G, Word))
    return hex(Word) + " → 番地 " +
           hex(support::endian::read64le(F.base() + Word));
  uint64_t Import = Imports.find(Word);
  if (Import != NOS_NO_INDEX)
    return hex(Word) + " → インポート " + Imports.text(Import);
  return hex(Word);
}

class NOSDumper : public objdump::Dumper {
public:
  explicit NOSDumper(const NOSObjectFileBase &O)
      : Dumper(O), Obj(O), F(O.getNOSFile()) {}

  void printPrivateHeaders() override;
  void printDynamicRelocations() override;

private:
  void printHead();
  void printTables();
  void printArchitectures();

  void printChunks(const NOSObjectFile &O);
  void printObjectImports(const NOSObjectFile &O);
  void printObjectPaths(const NOSObjectFile &O);
  void printObjectDebug();

  void printRegions(const NOSImageFile &I);
  void printImports(const NOSImageFile &I);
  void printExports(const NOSImageFile &I);
  void printForwards(const NOSImageFile &I);
  void printPaths(const NOSImageFile &I);
  void printThread(const NOSImageFile &I);
  void printFunctionTables(const NOSImageFile &I);
  void printLanguages(const NOSImageFile &I);
  void printAttached();
  void printDebugID();
  void printProvenance();
  void printDriver();
  void printKernel(const NOSImageFile &I);

  const NOSObjectFileBase &Obj;
  const NOSFile &F;
};

} // namespace

std::unique_ptr<Dumper> objdump::createNOSDumper(const NOSObjectFileBase &Obj) {
  return std::make_unique<NOSDumper>(Obj);
}

void NOSDumper::printPrivateHeaders() {
  printHead();
  printTables();
  printArchitectures();
  if (const auto *O = dyn_cast<NOSObjectFile>(&Obj)) {
    printChunks(*O);
    printObjectImports(*O);
    printObjectPaths(*O);
    printObjectDebug();
    return;
  }
  const auto &I = cast<NOSImageFile>(Obj);
  OS << "\nアーキテクチャー " << I.getArchitectureName() << " から見た物：\n";
  printRegions(I);
  printImports(I);
  printExports(I);
  printForwards(I);
  printPaths(I);
  printThread(I);
  printFunctionTables(I);
  printLanguages(I);
  printAttached();
  printDebugID();
  printProvenance();
  printDriver();
  printKernel(I);
}

void NOSDumper::printHead() {
  const nos_head &H = F.head();
  OS << "\n.NOS の頭：\n";
  OS << "  種類 " << getNOSKindName(H.kind) << "\n";
  if (H.name_bytes != 0)
    OS << "  名前 " << F.name() << "\n";
  OS << "  頭の大きさ " << H.head_bytes << " byte\n";
  OS << "  表の一覧 位置 " << hex(H.tables) << "  項 " << H.table_count
     << "  1 項 " << H.table_bytes << " byte\n";
}

void NOSDumper::printTables() {
  NOSSpan<nos_table> Tables = F.tables();
  OS << "\n表（" << Tables.size() << "）：\n";
  for (uint64_t I = 0; I < Tables.size(); ++I) {
    const nos_table &T = Tables[I];
    OS << "  [" << I << "] " << getNOSTableKindName(T.kind) << "  "
       << architectureText(F, T.architecture) << "  位置 " << hex(T.offset)
       << "  大きさ " << hex(T.bytes) << "  1 項 " << T.entry_bytes << "  旗 "
       << flagsText(T.flags, TableFlags) << "\n";
  }
}

void NOSDumper::printArchitectures() {
  bool Entry = nos_rule_file(F.kind())->flags & NOS_FILE_RULE_ENTRY;
  NOSSpan<nos_architecture> Architectures = F.architectures();
  OS << "\nアーキテクチャー（" << Architectures.size() << "）：\n";
  for (uint64_t I = 0; I < Architectures.size(); ++I) {
    const nos_architecture &A = Architectures[I];
    OS << "  [" << I << "] " << F.text(A.name, A.name_bytes);
    if (Entry)
      OS << "  入口 " << hex(A.entry);
    OS << "  旗 " << flagsText(A.flags, ArchitectureFlags) << "\n";
    std::vector<StringRef> Features = F.names(A.feature_first, A.feature_count);
    OS << "      要る機能 "
       << (Features.empty() ? std::string("（下限だけ）") : join(Features, ","))
       << "\n";
  }
}

//===----------------------------------------------------------------------===//
// .NOBJ
//===----------------------------------------------------------------------===//

void NOSDumper::printChunks(const NOSObjectFile &O) {
  NOSSpan<nos_chunk> Chunks = O.getChunks();
  OS << "\n塊（" << Chunks.size() << "）：\n";
  for (uint64_t I = 0; I < Chunks.size(); ++I) {
    const nos_chunk &C = Chunks[I];
    OS << "  [" << I << "] " << getNOSChunkKindName(C.kind) << "  旗 "
       << flagsText(C.flags, ChunkFlags) << "  翻訳単位 " << C.unit << "  揃え "
       << C.align << "  大きさ " << hex(C.bytes) << "  書き換え "
       << C.reloc_count;
    if (C.entry_bytes != 0)
      OS << "  1 項 " << C.entry_bytes;
    if (C.table != 0)
      OS << "  表 " << getNOSTableKindName(C.table);
    if (C.name_bytes != 0)
      OS << "  名前 " << F.text(C.name, C.name_bytes);
    if (C.feature_count != 0)
      OS << "  機能 " << join(F.names(C.feature_first, C.feature_count), ",");
    OS << "\n";
  }
}

void NOSDumper::printObjectImports(const NOSObjectFile &O) {
  NOSSpan<nos_obj_import> Imports = O.getObjectImports();
  if (Imports.empty())
    return;
  OS << "\nインポートの相手（" << Imports.size() << "）：\n";
  for (uint64_t I = 0; I < Imports.size(); ++I)
    OS << "  [" << I << "] "
       << F.text(Imports[I].library, Imports[I].library_bytes) << "  旗 "
       << flagsText(Imports[I].flags, ImportFlags) << "\n";
}

void NOSDumper::printObjectPaths(const NOSObjectFile &O) {
  NOSSpan<nos_obj_path> Paths = O.getObjectPaths();
  if (Paths.empty())
    return;
  NOSSpan<nos_symbol> Symbols = O.getNOSSymbols();
  OS << "\n関数の任意の道（" << Paths.size() << "）：\n";
  for (const nos_obj_path &P : Paths)
    OS << "  " << F.key(&Symbols[P.base]).Name << " → "
       << F.key(&Symbols[P.entry]).Name << "  条件 "
       << conditionText(F, P.feature_first, P.feature_count, P.cpu, P.cpu_bytes)
       << "\n";
}

void NOSDumper::printObjectDebug() {
  uint64_t Functions =
      F.table<nos_obj_debug_function>(NOS_TABLE_OBJECT_DEBUG_FUNCTIONS).size();
  uint64_t Lines =
      F.table<nos_obj_debug_line>(NOS_TABLE_OBJECT_DEBUG_LINES).size();
  uint64_t Inlines = F.table<nos_debug_inline>(NOS_TABLE_DEBUG_INLINES).size();
  if (Functions + Lines + Inlines == 0)
    return;
  OS << "\nデバッグ情報：関数 " << Functions << "  行 " << Lines << "  展開 "
     << Inlines << "\n";
}

//===----------------------------------------------------------------------===//
// イメージ
//===----------------------------------------------------------------------===//

void NOSDumper::printRegions(const NOSImageFile &I) {
  NOSSpan<nos_region> Regions = F.regions();
  OS << "\n領域（" << I.getSectionRegions().size() << "）：\n";
  for (uint64_t Index : I.getSectionRegions()) {
    const nos_region &G = Regions[Index];
    OS << "  [" << Index << "] " << getNOSRegionKindName(G.kind) << "  "
       << architectureText(F, G.architecture) << "  位置 " << hex(G.offset)
       << "  大きさ " << hex(G.bytes) << "  揃え " << hex(G.align);
    if (const uint8_t *Map = nos_region_map(&F.raw(), &G)) {
      uint64_t Words = 0;
      for (uint64_t B = 0, E = (G.bytes / 8 + 7) / 8; B < E; ++B)
        Words += llvm::popcount(Map[B]);
      OS << "  補正の表 " << hex(G.address_map) << "  補正の語 " << Words;
    }
    OS << "\n";
  }
}

void NOSDumper::printImports(const NOSImageFile &I) {
  NOSSpan<nos_library> Libraries = I.table<nos_library>(NOS_TABLE_LIBRARIES);
  if (Libraries.empty())
    return;
  NOSSpan<nos_import> Imports = I.table<nos_import>(NOS_TABLE_IMPORTS);
  OS << "\nインポート（ライブラリー " << Libraries.size() << "、名前 "
     << Imports.size() << "）：\n";
  for (const nos_library &L : Libraries) {
    OS << "  " << F.text(L.name, L.name_bytes) << "\n";
    for (uint64_t K = L.import_first; K < L.import_first + L.import_count;
         ++K) {
      const nos_import &M = Imports[K];
      NOSKey Key = F.key(&M);
      OS << "    " << Key.Name << "  形 " << shapeText(Key.Shape) << "  語 "
         << hex(M.word);
      if (M.addend != 0)
        OS << "  加数 " << static_cast<int64_t>(M.addend);
      OS << "  旗 " << flagsText(M.flags, ImportFlags) << "\n";
    }
  }
}

void NOSDumper::printExports(const NOSImageFile &I) {
  NOSSpan<nos_export> Exports = F.table<nos_export>(NOS_TABLE_EXPORTS);
  if (Exports.empty())
    return;
  NOSSpan<nos_export_address> Addresses =
      I.table<nos_export_address>(NOS_TABLE_EXPORT_ADDRESSES);
  NOSSpan<nos_choice> Choices = I.table<nos_choice>(NOS_TABLE_CHOICES);
  OS << "\nエクスポート（" << Exports.size() << "）：\n";
  for (uint64_t E = 0; E < Exports.size(); ++E) {
    NOSKey Key = F.key(&Exports[E]);
    const nos_export_address &A = Addresses[E];
    OS << "  " << Key.Name << "  形 " << shapeText(Key.Shape) << "  旗 "
       << flagsText(Exports[E].flags, ExportFlags);
    if (!(A.flags & NOS_EXPORT_ADDRESS_WORD)) {
      OS << "  番地 " << hex(A.offset) << "\n";
      continue;
    }
    OS << "  道の語 " << hex(A.offset) << "  旗 "
       << flagsText(A.flags, ExportAddressFlags) << "\n";
    const nos_path *P = I.findPath(A.offset);
    for (uint64_t C = P->choice_first; C < P->choice_first + P->choice_count;
         ++C)
      OS << "      [" << C << "] 入口 " << hex(Choices[C].entry) << "  条件 "
         << choiceText(F, Choices[C]) << "\n";
  }
}

void NOSDumper::printForwards(const NOSImageFile &I) {
  NOSSpan<nos_forward> Forwards = F.table<nos_forward>(NOS_TABLE_FORWARDS);
  if (Forwards.empty())
    return;
  NOSSpan<nos_library> Libraries = I.table<nos_library>(NOS_TABLE_LIBRARIES);
  OS << "\n転送（" << Forwards.size() << "）：\n";
  for (const nos_forward &W : Forwards) {
    NOSKey Key = F.key(&W);
    const nos_library &L = Libraries[W.library];
    OS << "  " << Key.Name << "  形 " << shapeText(Key.Shape) << "  転送の先 "
       << F.text(L.name, L.name_bytes) << "\n";
  }
}

void NOSDumper::printPaths(const NOSImageFile &I) {
  NOSSpan<nos_path> Paths = I.table<nos_path>(NOS_TABLE_PATHS);
  if (Paths.empty())
    return;
  NOSSpan<nos_choice> Choices = I.table<nos_choice>(NOS_TABLE_CHOICES);
  OS << "\n関数の任意の道（語 " << Paths.size() << "、道 " << Choices.size()
     << "）：\n";
  for (const nos_path &P : Paths) {
    OS << "  語 " << hex(P.word) << "\n";
    for (uint64_t C = P.choice_first; C < P.choice_first + P.choice_count; ++C)
      OS << "    [" << C << "] 入口 " << hex(Choices[C].entry) << "  条件 "
         << choiceText(F, Choices[C]) << "\n";
  }
}

void NOSDumper::printThread(const NOSImageFile &I) {
  NOSSpan<nos_thread> Thread = I.table<nos_thread>(NOS_TABLE_THREAD);
  if (Thread.empty())
    return;
  const nos_thread &T = Thread[0];
  OS << "\nスレッドごとのデータ：テンプレート " << hex(T.template_offset)
     << "  初めの値 " << hex(T.file_bytes) << "  全体 " << hex(T.total_bytes)
     << "  揃え " << hex(T.align) << "  thread_index の語 "
     << (T.index_offset == NOS_NO_INDEX ? std::string("無し")
                                        : hex(T.index_offset))
     << "\n";
}

void NOSDumper::printFunctionTables(const NOSImageFile &I) {
  for (const FunctionTable &Table : FunctionTables) {
    NOSSpan<uint64_t> Functions = I.table<uint64_t>(Table.Kind);
    if (Functions.empty())
      continue;
    OS << "\n"
       << Table.Title << "（" << getNOSTableKindName(Table.Kind) << " "
       << Functions.size() << "）：\n";
    for (uint64_t Function : Functions)
      OS << "  " << hex(Function) << "\n";
  }
}

void NOSDumper::printLanguages(const NOSImageFile &I) {
  NOSSpan<nos_language> Languages = I.table<nos_language>(NOS_TABLE_LANGUAGES);
  if (Languages.empty())
    return;
  OS << "\n言語のランタイム（" << Languages.size() << "）：\n";
  for (const nos_language &L : Languages)
    OS << "  印 " << hex(L.mark) << "  捨てる関数 " << hex(L.discard) << "\n";
}

void NOSDumper::printAttached() {
  NOSSpan<nos_attached> Attached = F.table<nos_attached>(NOS_TABLE_ATTACHED);
  if (Attached.empty())
    return;
  OS << "\n添付のデータ（" << Attached.size() << "）：\n";
  for (const nos_attached &A : Attached)
    OS << "  " << F.text(A.name, A.name_bytes) << "  位置 " << hex(A.offset)
       << "  大きさ " << hex(A.bytes) << "\n";
}

void NOSDumper::printDebugID() {
  NOSSpan<nos_debug_id> ID = F.table<nos_debug_id>(NOS_TABLE_DEBUG_ID);
  if (ID.empty())
    return;
  OS << "\nDEBUG_ID "
     << toHex(ID.bytes().take_front(sizeof(nos_debug_id)),
              /*LowerCase=*/true)
     << "\n";
}

void NOSDumper::printProvenance() {
  const nos_table *T = F.tableEntry(NOS_TABLE_PROVENANCE);
  if (!T)
    return;
  const auto &P =
      *reinterpret_cast<const nos_provenance *>(F.base() + T->offset);
  auto Value = [&](uint64_t Position, uint64_t Bytes) {
    return F.bytes(T->offset + Position, Bytes);
  };
  OS << "\n出どころ：\n";
  if (P.hash_name_bytes != 0)
    OS << "  ハッシュ " << F.text(P.hash_name, P.hash_name_bytes) << "  "
       << toHex(Value(P.hash, P.hash_bytes), /*LowerCase=*/true) << "\n";
  if (P.signature_name_bytes != 0)
    OS << "  署名 " << F.text(P.signature_name, P.signature_name_bytes) << "  "
       << P.signature_bytes << " byte  署名した者の証明 " << P.signer_bytes
       << " byte\n";
}

void NOSDumper::printDriver() {
  NOSSpan<nos_driver> Driver = F.table<nos_driver>(NOS_TABLE_DRIVER);
  if (Driver.empty())
    return;
  OS << "\nドライバー：旗 " << flagsText(Driver[0].flags, DriverFlags) << "\n";
  NOSSpan<nos_driver_term> Terms =
      F.table<nos_driver_term>(NOS_TABLE_DRIVER_RULES);
  OS << "結び付けの規則（" << Terms.size() << "）：\n";
  for (uint64_t I = 0; I < Terms.size(); ++I) {
    const nos_driver_term &T = Terms[I];
    ArrayRef<uint8_t> Name = F.bytes(T.name, T.name_bytes);
    OS << "  [" << I << "] 種類 " << T.type << "  名前 "
       << StringRef(reinterpret_cast<const char *>(Name.data()), Name.size())
       << "  値 " << hex(T.value) << "  マスク " << hex(T.mask) << "  中身 "
       << T.data_bytes << " byte\n";
  }
}

void NOSDumper::printKernel(const NOSImageFile &I) {
  NOSSpan<nos_kernel> Kernel = I.table<nos_kernel>(NOS_TABLE_KERNEL);
  if (Kernel.empty())
    return;
  OS << "\nカーネル（" << Kernel.size() << "）：\n";
  for (const nos_kernel &K : Kernel)
    OS << "  段数 " << K.levels << "  イメージ " << hex(K.image_min) << "-"
       << hex(K.image_max) << "  ダイレクトマップ " << hex(K.direct_min) << "-"
       << hex(K.direct_max) << "  引き渡しの旗 " << hex(K.boot_flags) << "\n";
}

// 読み込みの時にカーネルが書く語（docs/nos.md の 3.3、3.4、3.6、3.12）
void NOSDumper::printDynamicRelocations() {
  const auto *I = dyn_cast<NOSImageFile>(&Obj);
  if (!I)
    return;
  ImportWords Imports(*I);
  NOSSpan<nos_region> Regions = F.regions();
  OS << "\n読み込みの時にカーネルが書く語（アーキテクチャー "
     << I->getArchitectureName() << "）：\n";

  OS << "番地の補正（ベースを足す語）：\n";
  for (uint64_t Index : I->getSectionRegions()) {
    const nos_region &G = Regions[Index];
    const uint8_t *Map = nos_region_map(&F.raw(), &G);
    if (!Map)
      continue;
    for (uint64_t Word = 0; Word < G.bytes / 8; ++Word)
      if ((Map[Word / 8] >> (Word % 8)) & 1) {
        uint64_t At = G.offset + Word * 8;
        OS << "  " << hex(At) << "  "
           << hex(support::endian::read64le(F.base() + At)) << "\n";
      }
  }

  NOSSpan<nos_import> ImportTable = I->table<nos_import>(NOS_TABLE_IMPORTS);
  if (!ImportTable.empty()) {
    OS << "インポートの語：\n";
    for (uint64_t K = 0; K < ImportTable.size(); ++K) {
      const nos_import &M = ImportTable[K];
      OS << "  " << hex(M.word) << "  " << Imports.text(K);
      if (M.addend != 0)
        OS << " + " << static_cast<int64_t>(M.addend);
      OS << "  旗 " << flagsText(M.flags, ImportFlags) << "\n";
    }
  }

  NOSSpan<nos_path> Paths = I->table<nos_path>(NOS_TABLE_PATHS);
  if (!Paths.empty()) {
    OS << "道の語：\n";
    for (const nos_path &P : Paths)
      OS << "  " << hex(P.word) << "  CHOICES [" << P.choice_first << ", "
         << P.choice_first + P.choice_count << ")\n";
  }

  NOSSpan<nos_thread> Thread = I->table<nos_thread>(NOS_TABLE_THREAD);
  if (!Thread.empty() && Thread[0].index_offset != NOS_NO_INDEX)
    OS << "thread_index の語：\n  " << hex(Thread[0].index_offset) << "\n";
}

//===----------------------------------------------------------------------===//
// -r と -t
//===----------------------------------------------------------------------===//

static std::string addendText(int64_t Addend) {
  if (Addend == 0)
    return "";
  uint64_t Magnitude = Addend < 0 ? 0 - static_cast<uint64_t>(Addend)
                                  : static_cast<uint64_t>(Addend);
  return (Addend < 0 ? "-" : "+") + hex(Magnitude);
}

Error objdump::getNOSRelocationValueString(const NOSObjectFile *Obj,
                                           const RelocationRef &Rel,
                                           SmallVectorImpl<char> &Result) {
  raw_svector_ostream OS(Result);
  int64_t Addend = Obj->getRelocationAddend(Rel.getRawDataRefImpl());
  symbol_iterator Symbol = Rel.getSymbol();
  if (Symbol == Obj->symbol_end()) {
    // 相手の名前を持たない種類（THREAD_INDEX_RELATIVE32）は、加数だけ
    OS << (Addend == 0 ? std::string("0") : addendText(Addend));
    return Error::success();
  }
  Expected<StringRef> Name = Symbol->getName();
  if (!Name)
    return Name.takeError();
  OS << *Name << addendText(Addend);
  return Error::success();
}

void objdump::printNOSSymbolDetails(raw_ostream &OS,
                                    const NOSObjectFileBase &Obj,
                                    const SymbolRef &Symbol) {
  const NOSFile &F = Obj.getNOSFile();
  DataRefImpl Ref = Symbol.getRawDataRefImpl();
  OS << "  形 " << shapeText(Obj.getSymbolShape(Ref));

  if (const auto *O = dyn_cast<NOSObjectFile>(&Obj)) {
    const nos_symbol &S = O->getNOSSymbol(Ref);
    OS << "  旗 " << flagsText(S.flags, SymbolFlags);
    if (S.import_index != NOS_NO_INDEX) {
      const nos_obj_import &I = O->getObjectImports()[S.import_index];
      OS << "  インポート " << F.text(I.library, I.library_bytes) << "  旗 "
         << flagsText(I.flags, ImportFlags);
    }
    return;
  }

  const auto &Image = cast<NOSImageFile>(Obj);
  const NOSImageSymbol &S = Image.getImageSymbol(Ref);
  switch (S.Kind) {
  case NOSImageSymbol::Export:
    OS << "  エクスポート  旗 "
       << flagsText(F.table<nos_export>(NOS_TABLE_EXPORTS)[S.Entry].flags,
                    ExportFlags);
    if (Image.table<nos_export_address>(NOS_TABLE_EXPORT_ADDRESSES)[S.Entry]
            .flags &
        NOS_EXPORT_ADDRESS_WORD)
      OS << "  道 下限";
    return;
  case NOSImageSymbol::Path:
    OS << "  道 "
       << choiceText(F, Image.table<nos_choice>(NOS_TABLE_CHOICES)[S.Choice]);
    return;
  case NOSImageSymbol::Import: {
    const nos_import &M = Image.table<nos_import>(NOS_TABLE_IMPORTS)[S.Entry];
    OS << "  インポート " << importLibrary(Image, S.Entry) << "  語 "
       << hex(M.word) << "  旗 " << flagsText(M.flags, ImportFlags);
    return;
  }
  }
}

//===----------------------------------------------------------------------===//
// -u
//===----------------------------------------------------------------------===//

// .NOBJ の塊の中の位置 Offset を書き換える項の、相手と加数。無ければ空
static std::string relocationAt(const NOSObjectFile &O, const nos_chunk &C,
                                uint64_t Offset) {
  NOSSpan<nos_relocation> Relocations = O.getNOSFile().chunkRelocations(C);
  auto It = llvm::partition_point(
      Relocations, [&](const nos_relocation &R) { return R.offset < Offset; });
  if (It == Relocations.end() || It->offset != Offset)
    return {};
  std::string Addend = addendText(static_cast<int64_t>(It->addend));
  if (nos_rule_reloc(It->kind)->flags & NOS_RELOC_RULE_NO_SYMBOL)
    return getNOSRelocationKindName(It->kind) + Addend;
  return O.getNOSFile().key(&O.getNOSSymbols()[It->symbol]).Name.str() + Addend;
}

// .NOBJ の UNWIND の塊の記録（struct nos_obj_unwind と saved の語）。start と scope は書き換えの項で指す
// （docs/nos.md の 3.8）
static void printObjectUnwind(raw_ostream &OS, const NOSObjectFile &O) {
  NOSSpan<nos_chunk> Chunks = O.getChunks();
  StringRef Architecture = O.getArchitectureName();
  bool Any = false;
  for (uint64_t K = 0; K < Chunks.size(); ++K) {
    const nos_chunk &C = Chunks[K];
    if (C.kind != NOS_CHUNK_UNWIND)
      continue;
    Any = true;
    ArrayRef<uint8_t> Data = O.getNOSFile().chunkData(C);
    uint64_t Records = C.bytes / C.entry_bytes;
    OS << "塊 [" << K << "]（記録 " << Records << "、1 項 " << C.entry_bytes
       << " byte）：\n";
    // 知っている大きさより短い記録は、後ろを 0 として読む（docs/nos.md の 5.1）
    std::vector<uint64_t> Record(std::max<uint64_t>(
        C.entry_bytes / 8, sizeof(nos_obj_unwind) / sizeof(uint64_t)));
    constexpr uint64_t FrameWord = offsetof(nos_obj_unwind, frame) / 8;
    uint64_t Saved = Record.size() - sizeof(nos_obj_unwind) / sizeof(uint64_t);
    for (uint64_t R = 0; R < Records; ++R) {
      uint64_t At = R * C.entry_bytes;
      std::fill(Record.begin(), Record.end(), 0);
      std::memcpy(Record.data(), Data.data() + At, C.entry_bytes);
      const auto &U = *reinterpret_cast<const nos_obj_unwind *>(Record.data());
      std::string Start =
          relocationAt(O, C, At + offsetof(nos_obj_unwind, start));
      std::string Scope =
          relocationAt(O, C, At + offsetof(nos_obj_unwind, scope));
      OS << "  [" << R << "] 先頭 " << (Start.empty() ? hex(U.start) : Start)
         << "  長さ " << hex(U.length) << "  戻し方 "
         << frameText(Architecture, &Record[FrameWord], Saved);
      if (!Scope.empty() || U.scope != 0)
        OS << "  スコープ " << (Scope.empty() ? hex(U.scope) : Scope);
      OS << "\n";
    }
  }
  if (!Any)
    OS << "巻き戻しの記録は無い\n";
}

static void printImageUnwind(raw_ostream &OS, const NOSImageFile &I) {
  const NOSFile &F = I.getNOSFile();
  NOSSpan<nos_unwind> Unwind = I.table<nos_unwind>(NOS_TABLE_UNWIND);
  NOSSpan<nos_unwind_frame> Descs =
      I.table<nos_unwind_frame>(NOS_TABLE_UNWIND_DESCS);
  OS << "アーキテクチャー " << I.getArchitectureName() << "（UNWIND "
     << Unwind.size() << "、UNWIND_DESCS " << Descs.size() << "）：\n";
  if (Unwind.empty())
    return;
  ImportWords Imports(I);
  uint64_t SavedWords = (Descs.stride() - sizeof(nos_unwind_frame)) / 8;
  for (uint64_t K = 0; K < Unwind.size(); ++K) {
    const nos_unwind &U = Unwind[K];
    OS << "  [" << K << "] " << hex(U.start) << "-" << hex(U.start + U.length)
       << "  戻し方 [" << U.frame_desc << "] "
       << frameText(I.getArchitectureName(),
                    reinterpret_cast<const uint64_t *>(&Descs[U.frame_desc]),
                    SavedWords)
       << "\n";
    if (U.scope == 0)
      continue;
    const nos_unwind_scope *S = nos_unwind_scope_at(&F.raw(), U.scope);
    OS << "      スコープ " << hex(U.scope) << "  旗 "
       << flagsText(S->flags, ScopeFlags);
    if (S->matcher != 0)
      OS << "  型を照らす関数の語 " << wordText(I, Imports, S->matcher);
    OS << "\n";
    NOSSpan<nos_unwind_site> Sites(nos_unwind_sites(&F.raw(), S));
    for (uint64_t Site = 0; Site < Sites.size(); ++Site) {
      const nos_unwind_site &T = Sites[Site];
      OS << "        site [" << Site << "] " << hex(T.start) << "-"
         << hex(T.start + T.length) << "  着地 "
         << (T.landing == 0 ? std::string("無し") : hex(T.landing)) << "  節 ["
         << T.clause_first << ", " << T.clause_first + T.clause_count << ")\n";
    }
    NOSSpan<nos_unwind_clause> Clauses(nos_unwind_clauses(&F.raw(), S));
    for (uint64_t Clause = 0; Clause < Clauses.size(); ++Clause) {
      const nos_unwind_clause &C = Clauses[Clause];
      const nos_clause_rule *Rule = nos_rule_clause(C.kind);
      OS << "        節 [" << Clause << "] " << Rule->name;
      if (Rule->flags & NOS_CLAUSE_RULE_SELECTOR)
        OS << "  選ぶ番号 " << C.selector;
      if (Rule->flags & NOS_CLAUSE_RULE_TYPE)
        OS << "  型の語 " << wordText(I, Imports, C.type);
      OS << "\n";
    }
  }
}

void objdump::printNOSUnwindInfo(const NOSObjectFileBase *Obj) {
  if (const auto *O = dyn_cast<NOSObjectFile>(Obj))
    printObjectUnwind(outs(), *O);
  else
    printImageUnwind(outs(), cast<NOSImageFile>(*Obj));
}
