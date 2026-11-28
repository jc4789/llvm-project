//===- NOS.cpp - .NOS container, fat images and archives ------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS のコンテナ（nos.h の struct nos_file とスライス）、テーブルの一覧、
// スライスが一つでないイメージ、アーカイブの読み込み。検査の規則は Nocturne の
// common/nos_read.c と同じ（マップだけに要る規則は除く。NOS.h の頭）。
//
//===----------------------------------------------------------------------===//

#include "llvm/Object/NOS.h"
#include "NOSRead.h"
#include "llvm/Object/Error.h"
#include "llvm/Support/SwapByteOrder.h"

using namespace llvm;
using namespace llvm::object;
using namespace llvm::object::nos;

//===----------------------------------------------------------------------===//
// テーブルの一覧と機能の配列
//===----------------------------------------------------------------------===//

Error nos::readTableList(ArrayRef<uint8_t> Base, uint64_t List, uint32_t Count,
                         uint32_t Stride, ArrayRef<TableRule> Rules,
                         MutableArrayRef<NOSTable> Out,
                         MutableArrayRef<NOSTable> Dwarf) {
  for (uint32_t I = 0; I < Count; I++) {
    nos_table T = readKnown<nos_table>(Base, List + uint64_t(I) * Stride, Stride);
    if (T.offset % 8 || !within(T.offset, T.bytes, Base.size()))
      return createError("テーブルが範囲の外");
    bool IsDwarf = !Dwarf.empty() && T.type > NOS_IMAGE_DWARF &&
                   T.type - NOS_IMAGE_DWARF < Dwarf.size();
    bool Known = (T.type >= 1 && T.type < Rules.size()) || IsDwarf;
    if (!Known || (T.flags & 0xFFFCu)) {
      if (T.flags & NOS_TABLE_CRITICAL)
        return createError("知らない CRITICAL のテーブル（種類 " +
                           Twine(T.type) + "）");
      continue;
    }
    bool Detached = T.flags & NOS_TABLE_DETACHED;
    bool Critical = T.flags & NOS_TABLE_CRITICAL;
    NOSTable &Slot = IsDwarf ? Dwarf[T.type - NOS_IMAGE_DWARF] : Out[T.type];
    if (Slot.Present)
      return createError("同じ種類のテーブルが二つ（種類 " + Twine(T.type) +
                         "）");
    if (IsDwarf) {
      if (!Detached || Critical || T.entry_bytes)
        return createError("DWARF のテーブルは DETACHED の byte 列");
    } else {
      const TableRule &R = Rules[T.type];
      if (Detached != R.Detached || Critical != R.Critical)
        return createError("テーブルの CRITICAL か DETACHED が種類に合わない");
      if (R.MinBytes ? T.entry_bytes < R.MinBytes || T.entry_bytes % 8 ||
                           T.bytes % T.entry_bytes
                     : T.entry_bytes != 0)
        return createError("テーブルのエントリーの大きさ");
    }
    Slot = NOSTable{T.flags, T.entry_bytes, T.offset, T.bytes, true};
    if (!IsDwarf && Rules[T.type].One && Slot.count() != 1)
      return createError("一つだけのはずのテーブルのエントリーの数");
  }
  return Error::success();
}

Error nos::checkFeatures(ArrayRef<uint8_t> Slice, uint64_t At, uint32_t Count) {
  if (!arrayWithin(At, Count, 2, 2, Slice.size()))
    return createError("機能の配列がスライスの外");
  uint16_t Last = 0;
  for (uint32_t I = 0; I < Count; I++) {
    uint16_t Feature = readKnown<uint16_t>(Slice, At + 2 * uint64_t(I), 2);
    if (I && Feature <= Last)
      return createError("機能の配列が昇順でない");
    Last = Feature;
  }
  return Error::success();
}

//===----------------------------------------------------------------------===//
// コンテナ
//===----------------------------------------------------------------------===//

static const TableRule FileRules[] = {
    {},
    /* NOS_FILE_STRINGS */ {0, false, false, false},
    /* NOS_FILE_PROGRAM */ {NOS_MIN_PROGRAM, false, false, true},
    /* NOS_FILE_PROGRAM_NAMES */ {NOS_MIN_PROGRAM_NAME, false, false, false},
    /* NOS_FILE_OPENS */ {NOS_MIN_OPENS, false, false, false},
    /* NOS_FILE_RUN */ {NOS_MIN_RUN, true, false, true},
    /* NOS_FILE_ICONS */ {NOS_MIN_ICON, false, false, false},
    /* NOS_FILE_ICON_FRAMES */ {NOS_MIN_ICON_FRAME, false, false, false},
    /* NOS_FILE_ICON_DATA */ {0, false, false, false},
};
static_assert(std::size(FileRules) == NOS_FILE_ICON_DATA + 1,
              "コンテナのテーブルの決まり");

Expected<NOSFile> NOSFile::create(MemoryBufferRef Buffer) {
  if (!sys::IsLittleEndianHost)
    return createError(".NOS は little endian のホストだけで読める");
  ArrayRef<uint8_t> Bytes = arrayRefFromStringRef(Buffer.getBuffer());
  if (Bytes.size() < NOS_MIN_FILE)
    return createError("ファイルが .NOS のヘッダーより小さい");
  nos_file H = readKnown<nos_file>(Bytes, 0, NOS_MIN_FILE);
  static const uint8_t Magic[8] = {NOS_MAGIC_BYTES};
  if (std::memcmp(H.magic, Magic, sizeof Magic))
    return createError("magic が .NOS ではない");
  if (H.format != NOS_FORMAT)
    return createError("形式の番号を知らない（" + Twine(H.format) + "）");
  if (H.head_bytes < NOS_MIN_FILE || !within(0, H.head_bytes, Bytes.size()))
    return createError("ヘッダーの大きさが合わない");
  H = readKnown<nos_file>(Bytes, 0, H.head_bytes);
  if (H.kind < NOS_KIND_OBJECT || H.kind > NOS_KIND_KERNEL)
    return createError("種類を知らない（" + Twine(H.kind) + "）");
  if (H.slice_count &&
      (H.slice_bytes < NOS_MIN_SLICE || H.slice_bytes % 8 ||
       !arrayWithin(H.slices, H.slice_count, H.slice_bytes, 8, Bytes.size())))
    return createError("スライスの配列");
  if (Error E = checkTableArray(H.table_count, H.table_bytes, H.tables,
                                Bytes.size()))
    return std::move(E);
  bool Image = H.kind >= NOS_KIND_PROGRAM;
  if (!Image && H.slice_count != 1)
    return createError("オブジェクトとアーカイブのスライスは一つ");
  NOSFile File(Buffer, H);
  for (uint32_t I = 0; I < H.slice_count; I++) {
    nos_slice S = File.slice(I);
    if (S.machine != NOS_MACHINE_X86_64)
      continue; // 知らないマシンのスライスは選ばれないだけ
    if (!within(S.offset, S.bytes, Bytes.size()))
      return createError("スライスの範囲がファイルの外");
    if (Image && S.offset % 4096)
      return createError("イメージのスライスがページ境界にない");
    if (S.head % 8 || !within(S.head, 8, S.bytes))
      return createError("スライスのヘッダーがスライスの外");
  }
  NOSTable Tables[std::size(FileRules)];
  if (Error E = readTableList(Bytes, H.tables, H.table_count, H.table_bytes,
                              FileRules, Tables, {}))
    return std::move(E);
  bool Run = Tables[NOS_FILE_RUN].Present;
  if (Run && H.kind != NOS_KIND_PROGRAM)
    return createError("RUN はプログラムだけが持つ");
  if (!H.slice_count != Run)
    return createError(Run ? "RUN を持つファイルはスライスを持たない"
                           : "スライスがない");
  return File;
}

nos_slice NOSFile::slice(uint32_t Index) const {
  return readKnown<nos_slice>(arrayRefFromStringRef(Buffer.getBuffer()),
                              Head.slices + uint64_t(Index) * Head.slice_bytes,
                              Head.slice_bytes);
}

Expected<ArrayRef<uint8_t>> NOSFile::sliceBytes(uint32_t Index) const {
  nos_slice S = slice(Index);
  if (S.machine != NOS_MACHINE_X86_64)
    return createError("スライス " + Twine(Index) + " のマシンを知らない（" +
                       Twine(S.machine) + "）");
  return arrayRefFromStringRef(Buffer.getBuffer()).slice(S.offset, S.bytes);
}

//===----------------------------------------------------------------------===//
// 名前
//===----------------------------------------------------------------------===//

StringRef object::nosX86_64RelocationName(uint32_t Kind) {
  switch (static_cast<nos_x86_64_relocation>(Kind)) {
  case NOS_X86_64_ABS64:
    return "ABS64";
  case NOS_X86_64_ABS32:
    return "ABS32";
  case NOS_X86_64_ABS32S:
    return "ABS32S";
  case NOS_X86_64_PC32:
    return "PC32";
  case NOS_X86_64_PC64:
    return "PC64";
  case NOS_X86_64_BRANCH32:
    return "BRANCH32";
  case NOS_X86_64_SLOT32:
    return "SLOT32";
  case NOS_X86_64_SLOT32_LOAD:
    return "SLOT32_LOAD";
  case NOS_X86_64_TP32:
    return "TP32";
  case NOS_X86_64_TP_SLOT32:
    return "TP_SLOT32";
  case NOS_X86_64_TLS_DESCRIPTOR32:
    return "TLS_DESCRIPTOR32";
  case NOS_X86_64_TLS_CALL:
    return "TLS_CALL";
  case NOS_X86_64_TLS_OFFSET32:
    return "TLS_OFFSET32";
  case NOS_X86_64_TLS_OFFSET64:
    return "TLS_OFFSET64";
  case NOS_X86_64_SECTION32:
    return "SECTION32";
  case NOS_X86_64_SECTION64:
    return "SECTION64";
  case NOS_X86_64_SLOT32_BRANCH:
    return "SLOT32_BRANCH";
  }
  return StringRef();
}

uint32_t object::nosX86_64RelocationBytes(uint32_t Kind) {
  switch (static_cast<nos_x86_64_relocation>(Kind)) {
  case NOS_X86_64_ABS64:
  case NOS_X86_64_PC64:
  case NOS_X86_64_TLS_OFFSET64:
  case NOS_X86_64_SECTION64:
    return 8;
  case NOS_X86_64_ABS32:
  case NOS_X86_64_ABS32S:
  case NOS_X86_64_PC32:
  case NOS_X86_64_BRANCH32:
  case NOS_X86_64_SLOT32:
  case NOS_X86_64_SLOT32_LOAD:
  case NOS_X86_64_TP32:
  case NOS_X86_64_TP_SLOT32:
  case NOS_X86_64_TLS_DESCRIPTOR32:
  case NOS_X86_64_TLS_OFFSET32:
  case NOS_X86_64_SECTION32:
  case NOS_X86_64_SLOT32_BRANCH:
    return 4;
  case NOS_X86_64_TLS_CALL:
    return 2; // 印：call [rax] の 2 byte
  }
  return 0;
}

//===----------------------------------------------------------------------===//
// 開く入口
//===----------------------------------------------------------------------===//

Expected<std::unique_ptr<Binary>> object::createNOSBinary(MemoryBufferRef Buffer) {
  Expected<NOSFile> File = NOSFile::create(Buffer);
  if (!File)
    return File.takeError();
  switch (static_cast<nos_kind>(File->kind())) {
  case NOS_KIND_OBJECT:
    return NOSObjectFile::create(Buffer);
  case NOS_KIND_ARCHIVE:
    return NOSArchive::create(Buffer);
  case NOS_KIND_PROGRAM:
  case NOS_KIND_LIBRARY:
  case NOS_KIND_DRIVER:
  case NOS_KIND_KERNEL:
    if (File->sliceCount() == 1)
      return NOSImageFile::create(Buffer, 0);
    return NOSFatImage::create(Buffer);
  }
  llvm_unreachable("NOSFile::create が種類を確かめている");
}

Expected<std::unique_ptr<ObjectFile>>
object::createNOSObjectFile(MemoryBufferRef Buffer) {
  Expected<NOSFile> File = NOSFile::create(Buffer);
  if (!File)
    return File.takeError();
  switch (static_cast<nos_kind>(File->kind())) {
  case NOS_KIND_OBJECT:
    return NOSObjectFile::create(Buffer);
  case NOS_KIND_ARCHIVE:
    return createError("アーカイブはオブジェクトのファイルではない");
  case NOS_KIND_PROGRAM:
  case NOS_KIND_LIBRARY:
  case NOS_KIND_DRIVER:
  case NOS_KIND_KERNEL:
    if (File->sliceCount() != 1)
      return createError("スライスが " + Twine(File->sliceCount()) +
                         " 個のイメージ（スライスを一つ選ぶ）");
    return NOSImageFile::create(Buffer, 0);
  }
  llvm_unreachable("NOSFile::create が種類を確かめている");
}

Expected<std::unique_ptr<NOSFatImage>>
NOSFatImage::create(MemoryBufferRef Buffer) {
  Expected<NOSFile> File = NOSFile::create(Buffer);
  if (!File)
    return File.takeError();
  if (File->kind() < NOS_KIND_PROGRAM)
    return createError("イメージのファイルではない");
  return std::unique_ptr<NOSFatImage>(new NOSFatImage(Buffer, *File));
}

//===----------------------------------------------------------------------===//
// アーカイブ
//===----------------------------------------------------------------------===//

static const TableRule ArchiveRules[] = {
    {},
    /* NOS_ARCHIVE_STRINGS */ {0, false, false, false},
    /* NOS_ARCHIVE_MEMBERS */ {NOS_MIN_MEMBER, true, false, false},
    /* NOS_ARCHIVE_SYMBOLS */ {NOS_MIN_ARCHIVE_SYMBOL, true, false, false},
};
static_assert(std::size(ArchiveRules) == NOS_ARCHIVE_SYMBOLS + 1,
              "アーカイブのテーブルの決まり");

Expected<std::unique_ptr<NOSArchive>> NOSArchive::create(MemoryBufferRef Buffer) {
  Expected<NOSFile> File = NOSFile::create(Buffer);
  if (!File)
    return File.takeError();
  if (File->kind() != NOS_KIND_ARCHIVE)
    return createError("アーカイブのファイルではない");
  Expected<ArrayRef<uint8_t>> Slice = File->sliceBytes(0);
  if (!Slice)
    return Slice.takeError();
  std::unique_ptr<NOSArchive> A(new NOSArchive(Buffer, *Slice));
  if (Error E = A->readTables(File->slice(0).head))
    return std::move(E);
  return std::move(A);
}

Error NOSArchive::readTables(uint64_t Head) {
  Expected<nos_archive> H = readSliceHead<nos_archive>(Slice, Head, NOS_MIN_ARCHIVE);
  if (!H)
    return H.takeError();
  if (Error E = checkTableArray(H->table_count, H->table_bytes, H->tables,
                                Slice.size()))
    return E;
  NOSTable Tables[std::size(ArchiveRules)];
  if (Error E = readTableList(Slice, H->tables, H->table_count, H->table_bytes,
                              ArchiveRules, Tables, {}))
    return E;
  Strings = tableBytes(Slice, Tables[NOS_ARCHIVE_STRINGS]);
  Members = Tables[NOS_ARCHIVE_MEMBERS];
  Symbols = Tables[NOS_ARCHIVE_SYMBOLS];
  for (uint64_t I = 0; I < Members.count(); I++) {
    nos_member M = readKnown<nos_member>(Slice, Members.Offset + I * Members.EntryBytes,
                                         Members.EntryBytes);
    if (!isString(Strings, M.name))
      return createError("メンバー " + Twine(I) + " の名前");
    if (M.kind < NOS_MEMBER_OBJECT || M.kind > NOS_MEMBER_DATA)
      return createError("メンバー " + Twine(I) + " の種類を知らない");
    if (M.offset % 8 || !within(M.offset, M.bytes, Slice.size()))
      return createError("メンバー " + Twine(I) + " がスライスの外");
  }
  StringRef Last;
  for (uint64_t I = 0; I < Symbols.count(); I++) {
    nos_archive_symbol Y = readKnown<nos_archive_symbol>(
        Slice, Symbols.Offset + I * Symbols.EntryBytes, Symbols.EntryBytes);
    if (!isString(Strings, Y.name) || Y.member >= Members.count())
      return createError("索引のシンボル " + Twine(I));
    StringRef Name = stringAt(Strings, Y.name);
    if (I && Last.compare(Name) >= 0)
      return createError("索引が名前の昇順でない（" + Name + "）");
    Last = Name;
  }
  return Error::success();
}

NOSArchive::Member NOSArchive::getMember(uint32_t Index) const {
  nos_member M = readKnown<nos_member>(
      Slice, Members.Offset + uint64_t(Index) * Members.EntryBytes,
      Members.EntryBytes);
  StringRef Name = stringAt(Strings, M.name);
  return {Name, M.kind,
          MemoryBufferRef(toStringRef(Slice.slice(M.offset, M.bytes)), Name)};
}
