//===- Uefi.cpp -----------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// UEFI のアプリケーション（--kind=uefi）。UEFI 2.11 の 2.1.1 が、ファーム
// ウェアの読むイメージに PE32+ を求める：Subsystem は
// EFI_IMAGE_SUBSYSTEM_EFI_APPLICATION（10）、Machine は EFI_IMAGE_MACHINE_x64
// （0x8664）。ファームウェアはセクションを読み込み、base relocation を当てる
// （2.1.2）。ヘッダーの形は PE の形式（~/Nocturne-specs/pe-format.md）で、
// 構造体は llvm/Object/COFF.h のもの。
//
// DOS ヘッダーは、ファームウェアが PE ヘッダーの位置（e_lfanew）を読む 64 byte
// だけで、DOS のスタブを持たない。ImageBase は 0 で、イメージの中の値はベース
// 0 での値（.NOS のイメージと同じ）。リージョンがそのまま PE のセクションに
// なる。セクションはアドレスの昇順で隣り合い、どれも SectionAlignment の倍数
// （Section Table）なので、配置（Layout.cpp）は全部のリージョンを一つの
// アラインメント（layout.align）に揃え、それを SectionAlignment にする。最初の
// リージョンはヘッダーのページの後から始まる。
//
//===----------------------------------------------------------------------===//

#include "Writer.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/Object/COFF.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/MathExtras.h"
#include <cstring>

using namespace llvm;
using namespace llvm::object;

namespace lld::nos {

static constexpr uint32_t fileAlign = 512;
// ベースリロケーションのブロックは 4 KiB のページごと（The .reloc Section）。
static constexpr uint64_t relocationPage = 4096;
// データディレクトリーの数。PE 形式の文書（Microsoft の pe-format）の
// オプションヘッダーのデータディレクトリーの表の 16 項を全部書く。最後の項は
// 予約で 0。llvm/Object/COFF.h の NUM_DATA_DIRECTORIES は名前の付いた 15 項の
// 数で、表の全部ではない。
static constexpr uint32_t dataDirectories = 16;

namespace {
struct PeSection {
  const char *name;
  uint32_t characteristics;
  uint64_t address, memoryBytes, fileBytes;
  const uint8_t *data; // fileBytes の中身（ヘッダーを書いた後に写す）
  uint64_t fileOffset = 0;
};

class UefiWriter {
public:
  UefiWriter(const Ctx &ctx, const ImageLayout &layout, uint64_t entry)
      : ctx(ctx), layout(layout), entry(entry) {}
  void run();

private:
  void writeSections();
  void relocationBlocks();
  void writeHeaders(uint64_t headerBytes);

  const Ctx &ctx;
  const ImageLayout &layout;
  const uint64_t entry;
  std::vector<std::vector<uint8_t>> contents; // リージョンごとの中身
  std::vector<uint64_t> baseRelocations;
  std::vector<uint8_t> relocData;
  std::vector<PeSection> sections;
  std::vector<uint8_t> file;
};
} // namespace

static const char *sectionName(uint32_t kind) {
  switch (kind) {
  case NOS_REGION_CODE:
    return ".text";
  case NOS_REGION_CONSTANT:
    return ".rdata";
  case NOS_REGION_RELOCATED:
    return ".relro";
  case NOS_REGION_DATA:
    return ".data";
  }
  llvm_unreachable("リージョンの種類");
}

// ファイルに中身の無い DATA（0 で埋める部分だけ）は、初期化しないデータ
// （BSS）のセクション。
static uint32_t sectionCharacteristics(const OutputRegion &r) {
  switch (r.kind) {
  case NOS_REGION_CODE:
    return COFF::IMAGE_SCN_CNT_CODE | COFF::IMAGE_SCN_MEM_EXECUTE |
           COFF::IMAGE_SCN_MEM_READ;
  case NOS_REGION_CONSTANT:
  case NOS_REGION_RELOCATED:
    return COFF::IMAGE_SCN_CNT_INITIALIZED_DATA | COFF::IMAGE_SCN_MEM_READ;
  case NOS_REGION_DATA:
    return (r.fileBytes ? COFF::IMAGE_SCN_CNT_INITIALIZED_DATA
                        : COFF::IMAGE_SCN_CNT_UNINITIALIZED_DATA) |
           COFF::IMAGE_SCN_MEM_READ | COFF::IMAGE_SCN_MEM_WRITE;
  }
  llvm_unreachable("リージョンの種類");
}

void UefiWriter::writeSections() {
  std::vector<uint8_t *> base;
  for (const OutputRegion &r : layout.regions) {
    contents.emplace_back(r.fileBytes, r.kind == NOS_REGION_CODE ? 0xcc : 0x00);
    base.push_back(contents.back().data());
  }
  baseRelocations = writeRegions(ctx, layout, base);
  for (size_t i = 0; i < layout.regions.size(); i++) {
    const OutputRegion &r = layout.regions[i];
    sections.push_back({sectionName(r.kind), sectionCharacteristics(r),
                        r.address, r.memoryBytes, r.fileBytes,
                        contents[i].data()});
  }
}

// ページごとのブロック：PageRVA、BlockSize、IMAGE_REL_BASED_DIR64 の項。
// ブロックは 4 byte に揃え、詰め物は IMAGE_REL_BASED_ABSOLUTE。リロケーション
// が無くても、.reloc を持たないイメージを再配置できないとみなすファーム
// ウェアがあるので、項の無いブロックを一つ置く。
void UefiWriter::relocationBlocks() {
  auto put32 = [&](uint32_t v) {
    uint8_t b[4];
    support::endian::write32le(b, v);
    relocData.insert(relocData.end(), b, b + 4);
  };
  auto put16 = [&](uint16_t v) {
    uint8_t b[2];
    support::endian::write16le(b, v);
    relocData.insert(relocData.end(), b, b + 2);
  };
  if (baseRelocations.empty()) {
    put32(0);
    put32(8);
  }
  for (size_t i = 0; i < baseRelocations.size();) {
    uint64_t page = baseRelocations[i] & ~(relocationPage - 1);
    size_t end = i;
    while (end < baseRelocations.size() &&
           (baseRelocations[end] & ~(relocationPage - 1)) == page)
      end++;
    size_t count = end - i, padded = alignTo(count, 2);
    put32(uint32_t(page));
    put32(uint32_t(8 + 2 * padded));
    for (; i < end; i++)
      put16(uint16_t(COFF::IMAGE_REL_BASED_DIR64 << 12 |
                     (baseRelocations[i] & (relocationPage - 1))));
    if (padded != count)
      put16(COFF::IMAGE_REL_BASED_ABSOLUTE);
  }
  uint64_t end = sections.back().address + sections.back().memoryBytes;
  sections.push_back({".reloc",
                      COFF::IMAGE_SCN_CNT_INITIALIZED_DATA |
                          COFF::IMAGE_SCN_MEM_DISCARDABLE |
                          COFF::IMAGE_SCN_MEM_READ,
                      alignTo(end, layout.align), relocData.size(),
                      relocData.size(), relocData.data()});
}

void UefiWriter::writeHeaders(uint64_t headerBytes) {
  uint8_t *p = file.data();
  auto *dos = reinterpret_cast<dos_header *>(p);
  dos->Magic[0] = 'M';
  dos->Magic[1] = 'Z';
  dos->AddressOfNewExeHeader = sizeof(dos_header);
  p += sizeof(dos_header);
  std::memcpy(p, COFF::PEMagic, sizeof(COFF::PEMagic));
  p += sizeof(COFF::PEMagic);

  auto *coff = reinterpret_cast<coff_file_header *>(p);
  coff->Machine = COFF::IMAGE_FILE_MACHINE_AMD64;
  coff->NumberOfSections = sections.size();
  coff->SizeOfOptionalHeader =
      sizeof(pe32plus_header) + sizeof(data_directory) * dataDirectories;
  coff->Characteristics =
      COFF::IMAGE_FILE_EXECUTABLE_IMAGE | COFF::IMAGE_FILE_LARGE_ADDRESS_AWARE;
  p += sizeof(coff_file_header);

  auto *pe = reinterpret_cast<pe32plus_header *>(p);
  pe->Magic = COFF::PE32Header::PE32_PLUS;
  uint64_t code = 0, data = 0, zero = 0;
  for (const PeSection &s : sections) {
    if (s.characteristics & COFF::IMAGE_SCN_CNT_CODE)
      code += alignTo(s.fileBytes, fileAlign);
    else if (s.characteristics & COFF::IMAGE_SCN_CNT_UNINITIALIZED_DATA)
      zero += s.memoryBytes;
    else
      data += alignTo(s.fileBytes, fileAlign);
  }
  pe->SizeOfCode = code;
  pe->SizeOfInitializedData = data;
  pe->SizeOfUninitializedData = zero;
  pe->AddressOfEntryPoint = entry;
  pe->BaseOfCode = sections.front().address;
  pe->ImageBase = 0;
  pe->SectionAlignment = layout.align;
  pe->FileAlignment = fileAlign;
  pe->SizeOfImage = alignTo(
      sections.back().address + sections.back().memoryBytes, layout.align);
  pe->SizeOfHeaders = headerBytes;
  pe->Subsystem = COFF::IMAGE_SUBSYSTEM_EFI_APPLICATION;
  pe->DLLCharacteristics = COFF::IMAGE_DLL_CHARACTERISTICS_HIGH_ENTROPY_VA |
                           COFF::IMAGE_DLL_CHARACTERISTICS_DYNAMIC_BASE |
                           COFF::IMAGE_DLL_CHARACTERISTICS_NX_COMPAT;
  pe->NumberOfRvaAndSize = dataDirectories;
  p += sizeof(pe32plus_header);

  auto *dirs = reinterpret_cast<data_directory *>(p);
  dirs[COFF::BASE_RELOCATION_TABLE].RelativeVirtualAddress =
      sections.back().address;
  dirs[COFF::BASE_RELOCATION_TABLE].Size = relocData.size();
  p += sizeof(data_directory) * dataDirectories;

  for (const PeSection &s : sections) {
    auto *h = reinterpret_cast<coff_section *>(p);
    std::strncpy(h->Name, s.name, COFF::NameSize);
    h->VirtualSize = s.memoryBytes;
    h->VirtualAddress = s.address;
    h->SizeOfRawData = alignTo(s.fileBytes, fileAlign);
    h->PointerToRawData = s.fileBytes ? s.fileOffset : 0;
    h->Characteristics = s.characteristics;
    p += sizeof(coff_section);
  }
}

void UefiWriter::run() {
  writeSections();
  relocationBlocks();
  uint64_t headerBytes = alignTo(
      sizeof(dos_header) + sizeof(COFF::PEMagic) + sizeof(coff_file_header) +
          sizeof(pe32plus_header) + sizeof(data_directory) * dataDirectories +
          sizeof(coff_section) * sections.size(),
      fileAlign);
  assert(headerBytes <= layout.regions.front().address &&
         "最初のリージョンはヘッダーのページの後");
  uint64_t at = headerBytes;
  for (PeSection &s : sections) {
    if (s.address + s.memoryBytes > UINT32_MAX) {
      error("UEFI のイメージが 4 GiB を超える");
      return;
    }
    if (!s.fileBytes)
      continue;
    s.fileOffset = at;
    at += alignTo(s.fileBytes, fileAlign);
  }
  file.assign(at, 0);
  writeHeaders(headerBytes);
  for (const PeSection &s : sections)
    if (s.fileBytes)
      std::memcpy(file.data() + s.fileOffset, s.data, s.fileBytes);
  if (errorCount())
    return;
  writeFile(ctx.arg.output, file, true);
}

void writeUefi(Ctx &ctx, const ImageLayout &layout, uint64_t entry) {
  UefiWriter(ctx, layout, entry).run();
}

} // namespace lld::nos
