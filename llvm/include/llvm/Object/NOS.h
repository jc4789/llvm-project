//===- NOS.h - .NOS object files, images and archives -----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS（Nocturne の実行ファイル形式。形は llvm/BinaryFormat/nos.h、規則と理由は
// Nocturne の docs/nos.md）の読み込み。アーカイブを書くのは ArchiveWriter.cpp
// （object::Archive::K_NOS）。
//
// - NOSObjectFile：オブジェクトのスライス（NOS_KIND_OBJECT）。セクション、シンボル、
//   リロケーションはファイルのテーブルのまま。
// - NOSImageFile：イメージのスライス一つ（プログラム、ライブラリー、ドライバー、カーネル）。
//   イメージはセクションを持たないので、リージョン（DATA は中身の部分と 0 の部分に分ける）
//   と DWARF のテーブル（.debug_<部分>）をセクションとして見せる。シンボルは関数名
//   （NAMES）、エクスポート、インポート。リロケーションはベースリロケーション（ADD64）と
//   インポートで、オフセットはベース 0 のアドレス。
// - NOSFatImage：スライスが一つでないイメージ（nos fat の出力）。
// - NOSArchive：アーカイブ（メンバーは完全な .NOS のオブジェクトか、ツール用のデータ）。
//
// 開く時に、範囲、オーバーフロー、拡張の規則（docs/nos.md の 3 章）、使う値の形（番号の
// 範囲、名前の終端、並び）を確かめる。ページへのマップだけに要る規則（リージョンの最後の
// ページの残りが 0 であること、範囲の重なり、init などの範囲の置き場所）は、マップする側
// （Nocturne の common/nos_read.c）が確かめる：道具は、マップできないファイルの中身も
// 見せる。
//
// 数値は little endian。読み込みはエントリーをホストの構造体へ写すので、little endian の
// ホストだけで開ける（ほかのホストでは開く時にエラー）。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_OBJECT_NOS_H
#define LLVM_OBJECT_NOS_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/BitVector.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/Object/Binary.h"
#include "llvm/Object/ObjectFile.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/TargetParser/SubtargetFeature.h"
#include <memory>
#include <optional>
#include <string>

namespace llvm {
namespace object {

/// テーブルの一覧の、知っている種類のテーブル一つ。オフセットはスライスの先頭から。
struct NOSTable {
  uint32_t Flags = 0;
  uint32_t EntryBytes = 0; ///< 0 はエントリーに分けない byte 列
  uint64_t Offset = 0;
  uint64_t Bytes = 0;
  bool Present = false;

  /// エントリーの数。byte 列は byte の数。
  uint64_t count() const { return EntryBytes ? Bytes / EntryBytes : Bytes; }
};

/// .NOS のコンテナ：struct nos_file とスライスの配列。create がヘッダー、スライスの
/// 配列、コンテナのテーブルの一覧（知らない CRITICAL のテーブル）を確かめる。
class LLVM_ABI NOSFile {
public:
  static Expected<NOSFile> create(MemoryBufferRef Buffer);

  uint32_t kind() const { return Head.kind; }
  uint32_t sliceCount() const { return Head.slice_count; }
  /// スライス Index の記述（知る分。足りない後ろは 0）。
  nos_slice slice(uint32_t Index) const;
  /// スライス Index の範囲。マシンを知らないスライスはエラー（選ばれないだけで、
  /// ファイルは壊れていない）。
  Expected<ArrayRef<uint8_t>> sliceBytes(uint32_t Index) const;

private:
  NOSFile(MemoryBufferRef Buffer, const nos_file &Head)
      : Buffer(Buffer), Head(Head) {}

  MemoryBufferRef Buffer;
  nos_file Head;
};

/// x86-64 のリロケーションの名前（"ABS64" など。nos.h の名前から NOS_X86_64_ を除いた
/// もの）。知らない種類は空。
LLVM_ABI StringRef nosX86_64RelocationName(uint32_t Kind);
/// x86-64 のリロケーションが書く byte の数。知らない種類は 0。
LLVM_ABI uint32_t nosX86_64RelocationBytes(uint32_t Kind);

/// .NOS のファイルを、種類とスライスの数から NOSObjectFile、NOSImageFile、
/// NOSFatImage、NOSArchive のどれかとして開く。
LLVM_ABI Expected<std::unique_ptr<Binary>> createNOSBinary(MemoryBufferRef Buffer);
/// .NOS のスライス一つ（オブジェクトか、スライスが一つのイメージ）を開く。
LLVM_ABI Expected<std::unique_ptr<ObjectFile>>
createNOSObjectFile(MemoryBufferRef Buffer);

/// スライス一つの ObjectFile（NOSObjectFile と NOSImageFile）に共通の部分。
class LLVM_ABI NOSObjectFileBase : public ObjectFile {
public:
  static bool classof(const Binary *V) {
    return V->isNOSObject() || V->isNOSImage();
  }

  /// テーブルにあるシンボルの大きさ。
  virtual uint64_t getSymbolSize(DataRefImpl Symb) const = 0;
  /// リロケーションの A（オブジェクトはテーブルの addend、イメージのベース
  /// リロケーションはベース 0 での値、インポートは addend）。
  virtual int64_t getRelocationAddend(DataRefImpl Rel) const = 0;
  /// セクションが、マップした後も書き換えられるか（オブジェクトの DATA、ZERO、TLS_DATA、
  /// TLS_ZERO と、イメージの DATA のリージョン）。
  virtual bool isSectionWritable(DataRefImpl Sec) const = 0;

  bool is64Bit() const override { return true; }
  uint8_t getBytesInAddress() const override { return 8; }
  StringRef getFileFormatName() const override { return "nos-x86-64"; }
  Triple::ArchType getArch() const override { return Triple::x86_64; }
  Triple::OSType getOS() const override { return Triple::Nocturne; }
  /// x86 の逆アセンブラーは機能の指定なしで全部の命令を読むので、要求する機能
  /// （nos_x86_64_feature の番号）は LLVM の機能に直さない。
  Expected<SubtargetFeatures> getFeatures() const override {
    return SubtargetFeatures();
  }

protected:
  NOSObjectFileBase(unsigned Type, MemoryBufferRef Buffer)
      : ObjectFile(Type, Buffer) {}
};

/// オブジェクトのスライス。
class LLVM_ABI NOSObjectFile : public NOSObjectFileBase {
public:
  static Expected<std::unique_ptr<NOSObjectFile>> create(MemoryBufferRef Buffer);

  static bool classof(const Binary *V) { return V->isNOSObject(); }

  // テーブルの中身。番号と名前は開く時に確かめてある。
  uint32_t getNumberOfNOSSections() const { return Sections.count(); }
  nos_section getNOSSection(uint32_t Index) const;
  StringRef getNOSSectionName(uint32_t Index) const;
  /// 中身。ZERO と TLS_ZERO は空。
  ArrayRef<uint8_t> getNOSSectionContents(uint32_t Index) const;
  uint32_t getNumberOfNOSSymbols() const { return Symbols.count(); }
  nos_symbol getNOSSymbol(uint32_t Index) const;
  StringRef getNOSSymbolName(uint32_t Index) const;
  nos_relocation getNOSRelocation(uint64_t Index) const;
  uint32_t getNumberOfNOSGroups() const { return Groups.count(); }
  nos_group getNOSGroup(uint32_t Index) const;
  /// 契約の宣言への参照（NOS_OBJECT_CONTRACT_SYMBOLS）。symbol の昇順。
  uint32_t getNumberOfNOSContractSymbols() const { return Contracts.count(); }
  nos_contract_symbol getNOSContractSymbol(uint32_t Index) const;

  uint64_t getSymbolSize(DataRefImpl Symb) const override;
  int64_t getRelocationAddend(DataRefImpl Rel) const override;
  bool isSectionWritable(DataRefImpl Sec) const override;

  // ObjectFile
  void moveSymbolNext(DataRefImpl &Symb) const override;
  Expected<uint32_t> getSymbolFlags(DataRefImpl Symb) const override;
  basic_symbol_iterator symbol_begin() const override;
  basic_symbol_iterator symbol_end() const override;
  section_iterator section_begin() const override;
  section_iterator section_end() const override;
  bool isRelocatableObject() const override { return true; }

protected:
  Expected<StringRef> getSymbolName(DataRefImpl Symb) const override;
  Expected<uint64_t> getSymbolAddress(DataRefImpl Symb) const override;
  uint64_t getSymbolValueImpl(DataRefImpl Symb) const override;
  uint64_t getCommonSymbolSizeImpl(DataRefImpl Symb) const override;
  Expected<SymbolRef::Type> getSymbolType(DataRefImpl Symb) const override;
  Expected<section_iterator> getSymbolSection(DataRefImpl Symb) const override;

  void moveSectionNext(DataRefImpl &Sec) const override;
  Expected<StringRef> getSectionName(DataRefImpl Sec) const override;
  uint64_t getSectionAddress(DataRefImpl Sec) const override { return 0; }
  uint64_t getSectionIndex(DataRefImpl Sec) const override { return Sec.d.a; }
  uint64_t getSectionSize(DataRefImpl Sec) const override;
  Expected<ArrayRef<uint8_t>>
  getSectionContents(DataRefImpl Sec) const override;
  uint64_t getSectionAlignment(DataRefImpl Sec) const override;
  bool isSectionCompressed(DataRefImpl Sec) const override { return false; }
  bool isSectionText(DataRefImpl Sec) const override;
  bool isSectionData(DataRefImpl Sec) const override;
  bool isSectionBSS(DataRefImpl Sec) const override;
  bool isSectionVirtual(DataRefImpl Sec) const override;
  bool isDebugSection(DataRefImpl Sec) const override;
  relocation_iterator section_rel_begin(DataRefImpl Sec) const override;
  relocation_iterator section_rel_end(DataRefImpl Sec) const override;

  void moveRelocationNext(DataRefImpl &Rel) const override;
  uint64_t getRelocationOffset(DataRefImpl Rel) const override;
  symbol_iterator getRelocationSymbol(DataRefImpl Rel) const override;
  uint64_t getRelocationType(DataRefImpl Rel) const override;
  void getRelocationTypeName(DataRefImpl Rel,
                             SmallVectorImpl<char> &Result) const override;

private:
  NOSObjectFile(MemoryBufferRef Buffer, ArrayRef<uint8_t> Slice)
      : NOSObjectFileBase(ID_NOSObject, Buffer), Slice(Slice) {}
  Error readTables(uint64_t Head);
  Error checkSections() const;
  Error checkSymbols() const;
  Error checkGroups() const;
  Error checkContracts() const;

  ArrayRef<uint8_t> Slice;
  StringRef Strings;
  NOSTable Sections, Symbols, Relocations, Groups, Contracts;
};

/// イメージのスライス一つ。
class LLVM_ABI NOSImageFile : public NOSObjectFileBase {
public:
  /// Buffer の .NOS のファイルの、スライス Index のイメージ。
  static Expected<std::unique_ptr<NOSImageFile>> create(MemoryBufferRef Buffer,
                                                        uint32_t Index);

  static bool classof(const Binary *V) { return V->isNOSImage(); }

  /// インポートのリロケーションの種類（enum nos_relocate の外の番号）。ベース
  /// リロケーションの種類は run の kind（NOS_RELOCATE_ADD64）。
  static constexpr uint32_t ImportRelocation = 0x100;

  /// イメージのヘッダー。
  const nos_image &getNOSHeader() const { return Head; }
  /// ベースからのアドレス Address から Bytes byte の、ファイルの中の中身。
  /// 一つのリージョンの中身の部分に収まらなければ空。
  ArrayRef<uint8_t> getImageContents(uint64_t Address, uint64_t Bytes) const;

  uint64_t getSymbolSize(DataRefImpl Symb) const override;
  int64_t getRelocationAddend(DataRefImpl Rel) const override;
  bool isSectionWritable(DataRefImpl Sec) const override;

  // ObjectFile
  void moveSymbolNext(DataRefImpl &Symb) const override;
  Expected<uint32_t> getSymbolFlags(DataRefImpl Symb) const override;
  basic_symbol_iterator symbol_begin() const override;
  basic_symbol_iterator symbol_end() const override;
  section_iterator section_begin() const override;
  section_iterator section_end() const override;
  Expected<uint64_t> getStartAddress() const override { return Head.entry; }
  bool isRelocatableObject() const override { return false; }

protected:
  Expected<StringRef> getSymbolName(DataRefImpl Symb) const override;
  Expected<uint64_t> getSymbolAddress(DataRefImpl Symb) const override;
  uint64_t getSymbolValueImpl(DataRefImpl Symb) const override;
  uint64_t getCommonSymbolSizeImpl(DataRefImpl Symb) const override;
  Expected<SymbolRef::Type> getSymbolType(DataRefImpl Symb) const override;
  Expected<section_iterator> getSymbolSection(DataRefImpl Symb) const override;

  void moveSectionNext(DataRefImpl &Sec) const override;
  Expected<StringRef> getSectionName(DataRefImpl Sec) const override;
  uint64_t getSectionAddress(DataRefImpl Sec) const override;
  uint64_t getSectionIndex(DataRefImpl Sec) const override { return Sec.d.a; }
  uint64_t getSectionSize(DataRefImpl Sec) const override;
  Expected<ArrayRef<uint8_t>>
  getSectionContents(DataRefImpl Sec) const override;
  uint64_t getSectionAlignment(DataRefImpl Sec) const override;
  bool isSectionCompressed(DataRefImpl Sec) const override { return false; }
  bool isSectionText(DataRefImpl Sec) const override;
  bool isSectionData(DataRefImpl Sec) const override;
  bool isSectionBSS(DataRefImpl Sec) const override;
  bool isSectionVirtual(DataRefImpl Sec) const override;
  bool isDebugSection(DataRefImpl Sec) const override;
  relocation_iterator section_rel_begin(DataRefImpl Sec) const override;
  relocation_iterator section_rel_end(DataRefImpl Sec) const override;

  void moveRelocationNext(DataRefImpl &Rel) const override;
  uint64_t getRelocationOffset(DataRefImpl Rel) const override;
  symbol_iterator getRelocationSymbol(DataRefImpl Rel) const override;
  uint64_t getRelocationType(DataRefImpl Rel) const override;
  void getRelocationTypeName(DataRefImpl Rel,
                             SmallVectorImpl<char> &Result) const override;

private:
  /// 見せるセクション：リージョンの中身の部分と DATA の 0 で埋める部分（どちらも
  /// アドレスの昇順で先に並ぶ）、DWARF の部分。
  struct ImageSection {
    enum KindType : uint8_t { RegionContents, RegionZero, Dwarf } Kind;
    uint32_t Region;     ///< リージョンの番号。Dwarf は 0
    uint32_t RegionKind; ///< リージョンの enum nos_region_kind。Dwarf は 0
    std::string Name;
    uint64_t Address;
    uint64_t Bytes;
    ArrayRef<uint8_t> Contents; ///< RegionZero は空
    /// RegionContents のベースリロケーションの run（無ければ空）と、slot がこの中に
    /// あるインポートの番号（slot の昇順）。
    std::optional<nos_relocation_run> Run = std::nullopt;
    uint64_t BaseCount = 0;
    SmallVector<uint32_t, 0> Imports = {};
  };
  /// シンボルの表：関数名（同じ名前と番地のエクスポートがあるものは除く）、
  /// エクスポート、インポート。DataRefImpl の d.a が表、d.b が番号。
  enum SymbolTable : uint32_t { NamesTable, ExportsTable, ImportsTable, EndTable };

  NOSImageFile(MemoryBufferRef Buffer, ArrayRef<uint8_t> Slice,
               const nos_image &Head)
      : NOSObjectFileBase(ID_NOSImage, Buffer), Slice(Slice), Head(Head) {}
  Error checkHead() const;
  Error buildSections();
  Error readRelocationRuns();
  Error readImports();
  Error readNamesAndExports();
  Error checkUnwind() const;
  nos_region region(uint32_t Index) const;
  template <class T> T entry(uint32_t Table, uint64_t Index) const;
  StringRef string(uint32_t Table, uint32_t Offset) const;
  bool isString(uint32_t Table, uint32_t Offset) const;
  uint64_t symbolCount(uint32_t Table) const;
  /// d.b が表の終わりなら次の表の先頭へ、除いた関数名なら次へ進める。
  void skipToSymbol(DataRefImpl &Symb) const;
  /// Address を含むリージョンのセクションの番号。
  std::optional<uint32_t> sectionAt(uint64_t Address) const;
  section_iterator sectionIterator(std::optional<uint32_t> Index) const;
  /// ベースリロケーションの K 番目の、ベース 0 のアドレス。
  uint64_t baseRelocationAddress(const ImageSection &S, uint64_t K) const;

  ArrayRef<uint8_t> Slice;
  nos_image Head;
  NOSTable Tables[NOS_IMAGE_STACK_SIZES + 1];
  NOSTable DwarfTables[NOS_DWARF_PUBTYPES + 1];
  SmallVector<ImageSection, 8> Sections;
  uint32_t RegionSections = 0; ///< Sections の先頭のリージョンのセクションの数
  /// シンボルの表から除く NAMES のエントリー：同じ名前と番地のエクスポートがある
  /// もの、知らない旗のもの。
  BitVector SkippedNames;
  /// エクスポートの番号 → 同じ関数の NAMES の大きさ（無ければ 0）。
  SmallVector<uint64_t, 0> ExportBytes;
};

/// スライスが一つでないイメージ（nos fat の出力）。
class LLVM_ABI NOSFatImage : public Binary {
public:
  static Expected<std::unique_ptr<NOSFatImage>> create(MemoryBufferRef Buffer);

  static bool classof(const Binary *V) { return V->isNOSFatImage(); }

  uint32_t getNumberOfSlices() const { return File.sliceCount(); }
  uint32_t getSliceMachine(uint32_t Index) const {
    return File.slice(Index).machine;
  }
  Expected<std::unique_ptr<NOSImageFile>> getSlice(uint32_t Index) const {
    return NOSImageFile::create(Data, Index);
  }

private:
  NOSFatImage(MemoryBufferRef Buffer, const NOSFile &File)
      : Binary(ID_NOSFatImage, Buffer), File(File) {}

  NOSFile File;
};

/// アーカイブ。
class LLVM_ABI NOSArchive : public Binary {
public:
  struct Member {
    StringRef Name;
    uint32_t Kind; ///< enum nos_member_kind
    /// 中身。識別子はメンバーの名前。
    MemoryBufferRef Buffer;
  };

  static Expected<std::unique_ptr<NOSArchive>> create(MemoryBufferRef Buffer);

  static bool classof(const Binary *V) { return V->isNOSArchive(); }

  uint32_t getNumberOfMembers() const { return Members.count(); }
  Member getMember(uint32_t Index) const;
  /// 索引（SYMBOLS）があるか。
  bool hasSymbolTable() const { return Symbols.Present; }

private:
  NOSArchive(MemoryBufferRef Buffer, ArrayRef<uint8_t> Slice)
      : Binary(ID_NOSArchive, Buffer), Slice(Slice) {}
  Error readTables(uint64_t Head);

  ArrayRef<uint8_t> Slice;
  StringRef Strings;
  NOSTable Members, Symbols;
};

} // end namespace object
} // end namespace llvm

#endif // LLVM_OBJECT_NOS_H
