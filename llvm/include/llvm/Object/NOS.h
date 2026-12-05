//===- NOS.h - Nocturne .NOS files ------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS の形式（Nocturne の docs/nos.md）を読む。形式の定義と規則の検査は、Nocturne の木の common/nos.h と
// common/nos_read.h（9 章の一つの読み手）が持ち、ここはその上の C++ の包みと ObjectFile の型を持つ。リンカー、
// llvm-objdump、llvm-nm、JIT がこれを使う。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_OBJECT_NOS_H
#define LLVM_OBJECT_NOS_H

#include "common/nos.h"
#include "common/nos_read.h"

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Object/ObjectFile.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/TargetParser/Triple.h"
#include <cstdint>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace llvm {
namespace object {

/// 表の項の並び。項は知っている大きさより長くてよい（docs/nos.md の 3.1）ので、項の大きさ（stride）で進む。
template <typename T> class NOSSpan {
public:
  class iterator {
  public:
    using iterator_category = std::random_access_iterator_tag;
    using value_type = T;
    using difference_type = std::ptrdiff_t;
    using pointer = const T *;
    using reference = const T &;

    iterator() = default;
    iterator(const uint8_t *At, uint64_t Stride) : At(At), Stride(Stride) {}
    reference operator*() const { return *reinterpret_cast<const T *>(At); }
    pointer operator->() const { return reinterpret_cast<const T *>(At); }
    reference operator[](difference_type N) const { return *(*this + N); }
    iterator &operator++() {
      At += Stride;
      return *this;
    }
    iterator operator++(int) {
      iterator Old = *this;
      At += Stride;
      return Old;
    }
    iterator &operator--() {
      At -= Stride;
      return *this;
    }
    iterator &operator+=(difference_type N) {
      At += N * static_cast<difference_type>(Stride);
      return *this;
    }
    iterator operator+(difference_type N) const {
      iterator R = *this;
      return R += N;
    }
    iterator operator-(difference_type N) const { return *this + -N; }
    difference_type operator-(const iterator &O) const {
      return (At - O.At) / static_cast<difference_type>(Stride);
    }
    bool operator==(const iterator &O) const { return At == O.At; }
    bool operator!=(const iterator &O) const { return At != O.At; }
    bool operator<(const iterator &O) const { return At < O.At; }

  private:
    const uint8_t *At = nullptr;
    uint64_t Stride = sizeof(T);
  };

  NOSSpan() = default;
  explicit NOSSpan(nos_span S) : S(S) {}

  uint64_t size() const { return S.count; }
  bool empty() const { return S.count == 0; }
  /// 1 項の大きさ（知っている大きさ以上）。
  uint64_t stride() const { return S.stride; }
  const T &operator[](uint64_t I) const {
    return *reinterpret_cast<const T *>(S.at + I * S.stride);
  }
  /// 項 E の添字。E はこの並びの項である。
  uint64_t indexOf(const T &E) const {
    return (reinterpret_cast<const uint8_t *>(&E) - S.at) / S.stride;
  }
  iterator begin() const { return iterator(S.at, S.stride); }
  iterator end() const { return iterator(S.at + S.count * S.stride, S.stride); }
  /// 項の bytes の全体（知っている欄より後ろを含む）。
  ArrayRef<uint8_t> bytes() const { return {S.at, S.count * S.stride}; }
  nos_span raw() const { return S; }

private:
  nos_span S = {nullptr, 0, sizeof(T)};
};

/// 名前と呼び出しの形の印の組（docs/nos.md の 3.5）。形は SHAPES の語の bytes で、形の無い印は空。
struct NOSKey {
  StringRef Name;
  StringRef Shape;

  nos_key raw() const {
    return {Name.bytes_begin(), Name.size(), Shape.bytes_begin(), Shape.size()};
  }
  /// docs/nos.md の「byte の昇順」。
  int compare(const NOSKey &O) const {
    nos_key A = raw(), B = O.raw();
    return nos_compare_keys(&A, &B);
  }
  bool operator<(const NOSKey &O) const { return compare(O) < 0; }
  bool operator==(const NOSKey &O) const {
    return Name == O.Name && Shape == O.Shape;
  }
  bool operator!=(const NOSKey &O) const { return !(*this == O); }
};

/// nos_read で確かめたファイル。確かめた後の並びと引く関数は、全部ファイルの中を指す。
class LLVM_ABI NOSFile {
public:
  /// Buffer の全体を docs/nos.md の 9 章の規則で確かめる。Buffer の先頭が 8 byte に揃っていなければ、揃った写しを持つ。
  /// 断った時の文は、どの表のどの項かを書く。Buffer は、この NOSFile と写しが生きる間、生きている。
  static Expected<NOSFile> read(MemoryBufferRef Buffer);

  /// カーネルが確かめてマップしたイメージを、確かめ直さずに引く（nos_view）。マップしない表は無い物として返る。
  static NOSFile view(const void *Image);

  const nos_file &raw() const { return F; }
  const nos_head &head() const { return *F.head; }
  uint64_t kind() const { return F.head->kind; }
  bool isObject() const { return kind() == NOS_KIND_OBJECT; }
  bool isImage() const;
  /// ファイルの全体（nos_view では空）。
  ArrayRef<uint8_t> data() const { return {F.base, F.bytes}; }
  const uint8_t *base() const { return F.base; }

  /// 頭の name。オブジェクトは空。
  StringRef name() const { return text(F.head->name, F.head->name_bytes); }
  /// STRINGS の中の文字列。
  StringRef text(uint64_t Offset, uint64_t Bytes) const {
    return {reinterpret_cast<const char *>(F.strings.at + Offset), Bytes};
  }
  /// SHAPES の中の形の印の bytes。
  StringRef shapeBytes(uint64_t Offset, uint64_t Bytes) const {
    return {reinterpret_cast<const char *>(F.shapes.at + Offset), Bytes};
  }
  ArrayRef<uint64_t> shapeWords(uint64_t Offset, uint64_t Bytes) const {
    return {nos_shape(&F, Offset), Bytes / 8};
  }
  /// EXPORTS、FORWARDS、IMPORTS、SYMBOLS の項の (name, shape)。
  NOSKey key(const void *Entry) const {
    const uint64_t *W = static_cast<const uint64_t *>(Entry);
    return {text(W[0], W[1]), shapeBytes(W[2], W[3])};
  }
  /// NAMES の [First, First + Count) の名前。
  std::vector<StringRef> names(uint64_t First, uint64_t Count) const;

  /// Architecture（ARCHITECTURES の添字。NOS_NO_INDEX は共通の表だけ）から見える種類 Kind の表の一覧の項。無ければ
  /// nullptr。
  const nos_table *tableEntry(uint64_t Kind,
                              uint64_t Architecture = NOS_NO_INDEX) const {
    return nos_table_get(&F, Kind, Architecture);
  }
  /// Architecture から見える種類 Kind の表の項の並び。無ければ空。
  template <typename T>
  NOSSpan<T> table(uint64_t Kind, uint64_t Architecture = NOS_NO_INDEX) const {
    return NOSSpan<T>(nos_span_get(&F, Kind, Architecture));
  }
  /// 項に分けない表（STRINGS、SHAPES、ADDRESS_MAP）の中身。
  ArrayRef<uint8_t> tableBytes(uint64_t Kind,
                               uint64_t Architecture = NOS_NO_INDEX) const;
  NOSSpan<nos_table> tables() const { return NOSSpan<nos_table>(F.tables); }

  NOSSpan<nos_architecture> architectures() const {
    return NOSSpan<nos_architecture>(F.architectures);
  }
  StringRef architectureName(uint64_t Index) const {
    const nos_architecture &A = architectures()[Index];
    return text(A.name, A.name_bytes);
  }
  /// 名前でアーキテクチャーを引く。無ければ NOS_NO_INDEX。
  uint64_t findArchitecture(StringRef Name) const {
    return nos_architecture_find(&F, Name.bytes_begin(), Name.size());
  }
  NOSSpan<nos_region> regions() const { return NOSSpan<nos_region>(F.regions); }
  /// ファイルの中の [Offset, Offset + Bytes)。中身を持つ領域と、マップしない表の中身に使う。
  ArrayRef<uint8_t> bytes(uint64_t Offset, uint64_t Bytes) const {
    return {F.base + Offset, Bytes};
  }

  /// インポート Want を、このライブラリーの EXPORTS と FORWARDS に結ぶ相手（docs/nos.md の 3.4。nos_export_match）。
  nos_match matchExport(const NOSKey &Want) const {
    nos_key K = Want.raw();
    return nos_export_match(&F, &K);
  }

  /// オブジェクトの塊の中身。
  ArrayRef<uint8_t> chunkData(const nos_chunk &C) const {
    return {F.base + C.data_offset, C.bytes};
  }
  /// オブジェクトの塊の書き換えの項。
  NOSSpan<nos_relocation> chunkRelocations(const nos_chunk &C) const;

private:
  NOSFile() = default;

  std::shared_ptr<MemoryBuffer> Copy;
  nos_file F = {};
};

/// nos_read が断った物の場所と理由の文。
LLVM_ABI std::string describeNOSFault(const nos_fault &Fault);

/// 種類の番号の名前（nos.h の enum の名前から接頭辞を除いた物）。知らない番号は番号の文字列。
LLVM_ABI std::string getNOSKindName(uint64_t Kind);
LLVM_ABI std::string getNOSTableKindName(uint64_t Kind);
LLVM_ABI std::string getNOSRegionKindName(uint64_t Kind);
LLVM_ABI std::string getNOSChunkKindName(uint64_t Kind);
LLVM_ABI std::string getNOSRelocationKindName(uint64_t Kind);

/// .NOS のアーキテクチャーの名前（docs/nos.md の 3.11）と LLVM のアーキテクチャーの対応。知らない名前は
/// Triple::UnknownArch、知らないアーキテクチャーは空。
LLVM_ABI Triple::ArchType getNOSArchitectureType(StringRef Name);
LLVM_ABI StringRef getNOSArchitectureName(Triple::ArchType Arch);
/// .NOS のアーキテクチャーの名前の全部（表の順）。
LLVM_ABI SmallVector<StringRef> getNOSArchitectureNames();
/// 巻き戻しの記録の保たれるレジスターの語（UNWIND_DESCS の saved）の、並びの順のレジスターの名前。並びはアーキテクチャーの
/// ABI が決める（docs/nos.md の 3.8）。知らないアーキテクチャーは空。
LLVM_ABI ArrayRef<StringLiteral> getNOSUnwindSavedNames(StringRef Name);

/// ObjectFile の DataRefImpl に、64 bit の添字を入れる。
inline DataRefImpl toNOSRef(uint64_t Index) {
  DataRefImpl Ref;
  Ref.d.a = static_cast<uint32_t>(Index);
  Ref.d.b = static_cast<uint32_t>(Index >> 32);
  return Ref;
}
inline uint64_t fromNOSRef(DataRefImpl Ref) {
  return static_cast<uint64_t>(Ref.d.b) << 32 | Ref.d.a;
}

/// .NOBJ（NOSObjectFile）と、イメージの一つのアーキテクチャーから見た物（NOSImageFile）に共通の ObjectFile。
class LLVM_ABI NOSObjectFileBase : public ObjectFile {
public:
  const NOSFile &getNOSFile() const { return File; }
  /// ARCHITECTURES の添字。オブジェクトは 0。
  uint64_t getArchitectureIndex() const { return Architecture; }
  StringRef getArchitectureName() const {
    return File.architectureName(Architecture);
  }
  const nos_architecture &getNOSArchitecture() const {
    return File.architectures()[Architecture];
  }
  /// そのアーキテクチャーの下限の上に、コードが要る機能の名前（docs/nos.md の 3.11）。
  std::vector<StringRef> getRequiredFeatures() const;

  /// 名前の呼び出しの形の印の bytes。形の無い印は空。
  virtual StringRef getSymbolShape(DataRefImpl Symb) const = 0;
  /// 名前の大きさ。分からなければ 0。
  virtual uint64_t getSymbolSize(DataRefImpl Symb) const = 0;
  /// セクションの中身が、読み込みの後に書ける記憶か、実行できる記憶にあるか（docs/nos.md の 3.2）。
  virtual bool isSectionWritable(DataRefImpl Sec) const = 0;
  virtual bool isSectionExecutable(DataRefImpl Sec) const = 0;

  bool is64Bit() const override { return true; }
  uint8_t getBytesInAddress() const override { return 8; }
  StringRef getFileFormatName() const override { return FormatName; }
  Triple::ArchType getArch() const override;
  Triple::OSType getOS() const override { return Triple::Nocturne; }
  Expected<SubtargetFeatures> getFeatures() const override;
  Expected<uint64_t> getStartAddress() const override;

  static bool classof(const Binary *V) {
    return V->isNOSObject() || V->isNOSImageFile();
  }

protected:
  NOSObjectFileBase(unsigned int Type, MemoryBufferRef Source, NOSFile File,
                    uint64_t Architecture);

  uint64_t getCommonSymbolSizeImpl(DataRefImpl Symb) const override {
    return 0;
  }
  bool isSectionCompressed(DataRefImpl Sec) const override { return false; }

  NOSFile File;
  uint64_t Architecture;

private:
  std::string FormatName;
};

/// .NOBJ（docs/nos.md の 5 章）。セクションは塊で、番地は全部 0（リンクの前）、名前の番地は塊の中の位置である。
class LLVM_ABI NOSObjectFile : public NOSObjectFileBase {
public:
  static Expected<std::unique_ptr<NOSObjectFile>>
  create(MemoryBufferRef Source);

  NOSSpan<nos_chunk> getChunks() const {
    return File.table<nos_chunk>(NOS_TABLE_CHUNKS);
  }
  NOSSpan<nos_symbol> getNOSSymbols() const {
    return File.table<nos_symbol>(NOS_TABLE_SYMBOLS);
  }
  NOSSpan<nos_relocation> getNOSRelocations() const {
    return File.table<nos_relocation>(NOS_TABLE_RELOCATIONS);
  }
  NOSSpan<nos_obj_import> getObjectImports() const {
    return File.table<nos_obj_import>(NOS_TABLE_OBJECT_IMPORTS);
  }
  NOSSpan<nos_obj_path> getObjectPaths() const {
    return File.table<nos_obj_path>(NOS_TABLE_OBJECT_PATHS);
  }

  const nos_chunk &getChunk(DataRefImpl Sec) const {
    return getChunks()[fromNOSRef(Sec)];
  }
  const nos_symbol &getNOSSymbol(DataRefImpl Symb) const {
    return getNOSSymbols()[fromNOSRef(Symb)];
  }
  const nos_relocation &getNOSRelocation(DataRefImpl Rel) const {
    return getNOSRelocations()[fromNOSRef(Rel)];
  }
  int64_t getRelocationAddend(DataRefImpl Rel) const {
    return static_cast<int64_t>(getNOSRelocation(Rel).addend);
  }
  /// 名前のインポートの相手のライブラリーの名前。インポートでなければ空。
  StringRef getImportLibrary(const nos_symbol &Symbol) const;

  StringRef getSymbolShape(DataRefImpl Symb) const override;
  uint64_t getSymbolSize(DataRefImpl Symb) const override {
    return getNOSSymbol(Symb).size;
  }
  bool isSectionWritable(DataRefImpl Sec) const override;
  bool isSectionExecutable(DataRefImpl Sec) const override;

  void moveSymbolNext(DataRefImpl &Symb) const override;
  Expected<uint32_t> getSymbolFlags(DataRefImpl Symb) const override;
  basic_symbol_iterator symbol_begin() const override;
  basic_symbol_iterator symbol_end() const override;
  Expected<StringRef> getSymbolName(DataRefImpl Symb) const override;
  Expected<uint64_t> getSymbolAddress(DataRefImpl Symb) const override;
  uint64_t getSymbolValueImpl(DataRefImpl Symb) const override;
  Expected<SymbolRef::Type> getSymbolType(DataRefImpl Symb) const override;
  Expected<section_iterator> getSymbolSection(DataRefImpl Symb) const override;

  void moveSectionNext(DataRefImpl &Sec) const override;
  Expected<StringRef> getSectionName(DataRefImpl Sec) const override;
  uint64_t getSectionAddress(DataRefImpl Sec) const override { return 0; }
  uint64_t getSectionIndex(DataRefImpl Sec) const override {
    return fromNOSRef(Sec);
  }
  uint64_t getSectionSize(DataRefImpl Sec) const override {
    return getChunk(Sec).bytes;
  }
  Expected<ArrayRef<uint8_t>>
  getSectionContents(DataRefImpl Sec) const override;
  uint64_t getSectionAlignment(DataRefImpl Sec) const override {
    return getChunk(Sec).align;
  }
  bool isSectionText(DataRefImpl Sec) const override;
  bool isSectionData(DataRefImpl Sec) const override;
  bool isSectionBSS(DataRefImpl Sec) const override;
  bool isSectionVirtual(DataRefImpl Sec) const override;
  relocation_iterator section_rel_begin(DataRefImpl Sec) const override;
  relocation_iterator section_rel_end(DataRefImpl Sec) const override;
  section_iterator section_begin() const override;
  section_iterator section_end() const override;

  void moveRelocationNext(DataRefImpl &Rel) const override;
  uint64_t getRelocationOffset(DataRefImpl Rel) const override {
    return getNOSRelocation(Rel).offset;
  }
  symbol_iterator getRelocationSymbol(DataRefImpl Rel) const override;
  uint64_t getRelocationType(DataRefImpl Rel) const override {
    return getNOSRelocation(Rel).kind;
  }
  void getRelocationTypeName(DataRefImpl Rel,
                             SmallVectorImpl<char> &Result) const override;

  bool isRelocatableObject() const override { return true; }

  static bool classof(const Binary *V) { return V->isNOSObject(); }

private:
  NOSObjectFile(MemoryBufferRef Source, NOSFile File);

  /// 塊ごとのセクションの名前：塊の種類の名前に、表の塊は表の種類の名前を、ATTACHED は添付の名前を足した物。
  std::vector<std::string> ChunkNames;
};

/// イメージの一つのアーキテクチャーから見える名前。イメージは名前の表を持たないので、名前はエクスポート、その関数の任意の
/// 道（docs/nos.md の 3.12）、インポートの物である。
struct NOSImageSymbol {
  enum KindType : uint8_t {
    Export, ///< EXPORTS の Entry 番目
    Path,   ///< EXPORTS の Entry 番目の関数の、CHOICES の Choice 番目の道（下限の道でない物）
    Import, ///< IMPORTS の Entry 番目
  };
  KindType Kind;
  uint64_t Entry;
  uint64_t Choice;  ///< Path だけ。ほかは NOS_NO_INDEX
  uint64_t Address; ///< イメージの中の位置。Import は 0
  uint64_t Section; ///< 見える領域の並びの位置。Import は NOS_NO_INDEX
};

/// イメージ（.NOS、.NLIB、.NDRV、.NKRN）を、一つのアーキテクチャーから見た物（docs/nos.md の 2 章、3.1、7 章）。セクションは、
/// 共通の領域とそのアーキテクチャーの領域で、番地はイメージの中の位置である。表は、共通の表とそのアーキテクチャーの表が見える。
class LLVM_ABI NOSImageFile : public NOSObjectFileBase {
public:
  /// 見える領域の、REGIONS の添字の並び（位置の昇順）。
  ArrayRef<uint64_t> getSectionRegions() const { return Regions; }
  const nos_region &getRegion(DataRefImpl Sec) const {
    return File.regions()[Regions[fromNOSRef(Sec)]];
  }
  ArrayRef<NOSImageSymbol> getImageSymbols() const { return Symbols; }
  const NOSImageSymbol &getImageSymbol(DataRefImpl Symb) const {
    return Symbols[fromNOSRef(Symb)];
  }
  /// このアーキテクチャーから見える種類 Kind の表。
  template <typename T> NOSSpan<T> table(uint64_t Kind) const {
    return File.table<T>(Kind, Architecture);
  }
  /// エクスポートの番地。旗 WORD の項は、その語の道の下限の道の入口（docs/nos.md の 3.12）。
  uint64_t getExportAddress(uint64_t Export) const;
  /// 語 Word の PATHS の項。無ければ nullptr。
  const nos_path *findPath(uint64_t Word) const;
  /// 位置 Position を含む見える領域の、見える領域の並びの位置。無ければ NOS_NO_INDEX。
  uint64_t findSection(uint64_t Position) const;

  StringRef getSymbolShape(DataRefImpl Symb) const override;
  uint64_t getSymbolSize(DataRefImpl Symb) const override { return 0; }
  bool isSectionWritable(DataRefImpl Sec) const override;
  bool isSectionExecutable(DataRefImpl Sec) const override;

  void moveSymbolNext(DataRefImpl &Symb) const override;
  Expected<uint32_t> getSymbolFlags(DataRefImpl Symb) const override;
  basic_symbol_iterator symbol_begin() const override;
  basic_symbol_iterator symbol_end() const override;
  Expected<StringRef> getSymbolName(DataRefImpl Symb) const override;
  Expected<uint64_t> getSymbolAddress(DataRefImpl Symb) const override {
    return getImageSymbol(Symb).Address;
  }
  uint64_t getSymbolValueImpl(DataRefImpl Symb) const override {
    return getImageSymbol(Symb).Address;
  }
  Expected<SymbolRef::Type> getSymbolType(DataRefImpl Symb) const override;
  Expected<section_iterator> getSymbolSection(DataRefImpl Symb) const override;

  void moveSectionNext(DataRefImpl &Sec) const override;
  Expected<StringRef> getSectionName(DataRefImpl Sec) const override;
  uint64_t getSectionAddress(DataRefImpl Sec) const override {
    return getRegion(Sec).offset;
  }
  uint64_t getSectionIndex(DataRefImpl Sec) const override {
    return Regions[fromNOSRef(Sec)];
  }
  uint64_t getSectionSize(DataRefImpl Sec) const override {
    return getRegion(Sec).bytes;
  }
  Expected<ArrayRef<uint8_t>>
  getSectionContents(DataRefImpl Sec) const override;
  uint64_t getSectionAlignment(DataRefImpl Sec) const override {
    return getRegion(Sec).align;
  }
  bool isSectionText(DataRefImpl Sec) const override;
  bool isSectionData(DataRefImpl Sec) const override;
  bool isSectionBSS(DataRefImpl Sec) const override;
  bool isSectionVirtual(DataRefImpl Sec) const override;
  /// イメージは書き換えの項を持たない（番地の補正とインポートの語は、読み込みの時にカーネルが書く：docs/nos.md の 3.3、3.4）。
  relocation_iterator section_rel_begin(DataRefImpl Sec) const override;
  relocation_iterator section_rel_end(DataRefImpl Sec) const override;
  section_iterator section_begin() const override;
  section_iterator section_end() const override;

  void moveRelocationNext(DataRefImpl &Rel) const override;
  uint64_t getRelocationOffset(DataRefImpl Rel) const override;
  symbol_iterator getRelocationSymbol(DataRefImpl Rel) const override;
  uint64_t getRelocationType(DataRefImpl Rel) const override;
  void getRelocationTypeName(DataRefImpl Rel,
                             SmallVectorImpl<char> &Result) const override;

  bool isRelocatableObject() const override { return false; }

  static bool classof(const Binary *V) { return V->isNOSImageFile(); }

private:
  friend class NOSImage;
  NOSImageFile(MemoryBufferRef Source, NOSFile File, uint64_t Architecture);

  std::vector<uint64_t> Regions;
  std::vector<NOSImageSymbol> Symbols;
};

/// イメージの全体。一つのファイルが全部のアーキテクチャーのコードを持ち（docs/nos.md の 2 章）、アーキテクチャーごとに
/// NOSImageFile として見る。
class LLVM_ABI NOSImage : public Binary {
public:
  static Expected<std::unique_ptr<NOSImage>> create(MemoryBufferRef Source);

  const NOSFile &getNOSFile() const { return File; }
  uint64_t getNumberOfArchitectures() const {
    return File.architectures().size();
  }
  StringRef getArchitectureName(uint64_t Index) const {
    return File.architectureName(Index);
  }
  /// ARCHITECTURES の Index 番目から見た物。Index は項の数より小さい。
  std::unique_ptr<NOSImageFile> getArchitecture(uint64_t Index) const;
  /// 名前のアーキテクチャーから見た物。イメージがそのアーキテクチャーのコードを持たなければ誤り。
  Expected<std::unique_ptr<NOSImageFile>> getArchitecture(StringRef Name) const;

  static bool classof(const Binary *V) { return V->isNOSImage(); }

private:
  NOSImage(MemoryBufferRef Source, NOSFile File);

  NOSFile File;
};

} // end namespace object
} // end namespace llvm

#endif // LLVM_OBJECT_NOS_H
