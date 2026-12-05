//===- Uefi.cpp -----------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// UEFI のアプリケーション（--kind=uefi）。UEFI の仕様がアプリケーションに PE32+ を求めるので、一つのアーキテクチャーの
// 届く塊を、塊の種類ごとの区画に置いた PE32+ を書く（docs/nos.md の 8 章、PE/COFF の仕様）。ファームウェアが読み込みの
// 時に結ぶ物（インポート、スレッドごとのデータ、関数の任意の道、表、巻き戻し、添付）は持てない。番地の語は、PE の
// 基の書き換え（.reloc）で補正する。
//
//===----------------------------------------------------------------------===//

#include "Uefi.h"
#include "Arch.h"
#include "Output.h"
#include "Symbols.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/Support/Endian.h"
#include <deque>

using namespace llvm;
using namespace llvm::COFF;
using namespace llvm::support::endian;

namespace lld::nos {

namespace {

/// 塊の種類ごとの区画（PE/COFF の仕様の Special Sections）
struct SectionKind {
  uint64_t chunkKind;
  StringRef name;
  uint32_t characteristics;
};

const SectionKind sectionKinds[] = {
    {NOS_CHUNK_CODE, ".text", IMAGE_SCN_CNT_CODE | IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ},
    {NOS_CHUNK_CONSTANT, ".rdata", IMAGE_SCN_CNT_INITIALIZED_DATA | IMAGE_SCN_MEM_READ},
    {NOS_CHUNK_DATA, ".data",
     IMAGE_SCN_CNT_INITIALIZED_DATA | IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE},
    {NOS_CHUNK_ZERO, ".bss",
     IMAGE_SCN_CNT_UNINITIALIZED_DATA | IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE},
};

// PE/COFF の仕様の大きさ：MS-DOS の頭の e_lfanew の位置、署名、COFF の頭、PE32+ の任意の頭の決まった欄、データの
// ディレクトリーの項と数（Optional Header Data Directories の 16 項）、区画の頭。基の書き換えの塊は 4K のページごと
// （The .reloc Section）。
constexpr uint64_t dosNewHeaderField = 0x3c;
constexpr uint64_t dosHeaderBytes = 0x40;
constexpr uint64_t coffHeaderBytes = 20;
constexpr uint64_t optionalFixedBytes = 112;
constexpr uint64_t dataDirectoryBytes = 8;
constexpr uint64_t dataDirectoryCount = 16;
constexpr uint64_t sectionHeaderBytes = 40;
constexpr uint64_t baseRelocationPage = 4096;

struct Section {
  StringRef name;
  uint32_t characteristics = 0;
  std::vector<Chunk *> chunks;
  uint64_t rva = 0;
  uint64_t virtualBytes = 0;
  /// ファイルの中の位置と大きさ（中身を持たない区画は 0）
  uint64_t fileOffset = 0;
  uint64_t rawBytes = 0;
};

class UefiWriter {
public:
  explicit UefiWriter(Partition &p) : p(p), arch(*p.arch) {}
  void run();

private:
  bool check();
  void layout();
  void applyRelocations(Chunk &c);
  void buildBaseRelocations();
  void writeHeaders(uint8_t *b);
  uint64_t rvaOf(Chunk *c, uint64_t offset) const {
    c = placed(c);
    return c->piece->position + offset;
  }

  Partition &p;
  const Arch &arch;
  std::vector<Section> sections;
  std::deque<Piece> pieces;
  std::vector<uint64_t> dir64;
  std::vector<uint8_t> relocBlocks;
  uint64_t headerBytes = 0;
  uint64_t imageBytes = 0;
  /// 読み込んだ形（RVA で引く）
  std::vector<uint8_t> image;
};

bool UefiWriter::check() {
  if (!p.exports.empty() || !p.forwards.empty())
    error("UEFI のアプリケーションはエクスポートと転送を持てない");
  if (!p.paths.empty())
    error("UEFI のアプリケーションは関数の任意の道を持てない（道を選ぶ読み込みが無い）");
  for (ObjectInput *o : p.objects)
    for (Chunk &c : o->chunks) {
      if (!c.live)
        continue;
      if (c.isTable()) {
        error(c.describe() + "：UEFI のアプリケーションは表の塊を持てない");
        continue;
      }
      // 要る機能は、読み込みの時に確かめる者がいない（ブートローダーは下限を自分で確かめる：docs/nos.md の 8 章）
      if (c.kind() == NOS_CHUNK_CODE && !(c.raw->flags & NOS_CHUNK_ASSUMED) &&
          !c.features.empty())
        error(c.describe() + "：UEFI のアプリケーションのコードが、アーキテクチャーの下限の外の機能 「" +
              join(c.features, ",") + "」を要る");
      if (none_of(sectionKinds, [&](const SectionKind &k) { return k.chunkKind == c.kind(); }))
        error(c.describe() + "：" + object::getNOSChunkKindName(c.kind()) +
              " の塊は UEFI のアプリケーションに置けない");
    }
  return errorCount() == 0;
}

void UefiWriter::layout() {
  uint64_t page = arch.pageBytes;
  for (const SectionKind &k : sectionKinds) {
    Section s;
    s.name = k.name;
    s.characteristics = k.characteristics;
    for (ObjectInput *o : p.objects)
      for (Chunk &c : o->chunks)
        if (c.live && c.kind() == k.chunkKind)
          s.chunks.push_back(&c);
    if (!s.chunks.empty())
      sections.push_back(std::move(s));
  }
  // .reloc は書き換えの数が決まってから足す
  uint64_t sectionCount = sections.size() + 1;
  headerBytes = alignUp(dosHeaderBytes + sizeof(PEMagic) + coffHeaderBytes + optionalFixedBytes +
                            dataDirectoryCount * dataDirectoryBytes +
                            sectionCount * sectionHeaderBytes,
                        page);
  uint64_t rva = headerBytes;
  for (Section &s : sections) {
    s.rva = rva;
    uint64_t at = 0;
    for (Chunk *c : s.chunks) {
      if (c->raw->align > page) {
        error(c->describe() + "：揃え " + Twine(c->raw->align) +
              " が、区画の揃え（ページ " + Twine(page) + "）を超える");
        continue;
      }
      at = alignUp(at, c->raw->align);
      pieces.push_back({c->bytes(), c->raw->align, s.rva + at});
      c->piece = &pieces.back();
      at += c->bytes();
    }
    s.virtualBytes = at;
    bool zero = s.characteristics & IMAGE_SCN_CNT_UNINITIALIZED_DATA;
    s.rawBytes = zero ? 0 : alignUp(at, page);
    rva = alignUp(rva + at, page);
  }
  imageBytes = rva;
}

void UefiWriter::applyRelocations(Chunk &c) {
  uint64_t at = c.piece->position;
  for (const nos_relocation &r : c.relocations) {
    const Target &t = targetOf(c, r);
    auto fail = [&](const Twine &msg) { error(describeRelocation(c, r) + "：" + msg); };
    if (!t.isDefined()) {
      if (t.isImport())
        fail("UEFI のアプリケーションはインポートを持てない");
      continue; // 解けない名前は MarkLive が誤りにした
    }
    uint8_t *loc = image.data() + at + r.offset;
    int64_t S = static_cast<int64_t>(rvaOf(t.chunk, t.offset));
    int64_t A = static_cast<int64_t>(r.addend);
    int64_t P = static_cast<int64_t>(at + r.offset);
    auto put32 = [&](int64_t v) {
      if (v != static_cast<int32_t>(v))
        fail("値が 32 bit の幅に届かない（docs/nos.md の 5.4）");
      else
        write32le(loc, static_cast<uint32_t>(v));
    };
    switch (r.kind) {
    case NOS_RELOC_ABSOLUTE64:
      if (c.kind() == NOS_CHUNK_CODE) {
        fail("CODE の塊に番地の語は置けない");
        break;
      }
      // ImageBase は 0 で、番地の語は RVA を書き、ファームウェアが置いた番地を足す
      write64le(loc, S + A);
      dir64.push_back(at + r.offset);
      break;
    case NOS_RELOC_RELATIVE32:
      put32(S + A - P);
      break;
    case NOS_RELOC_RELATIVE64:
      write64le(loc, S + A - P);
      break;
    case NOS_RELOC_IMAGE64:
      write64le(loc, S + A);
      break;
    default:
      fail("UEFI のアプリケーションは、この書き換えを持てない（スレッドごとのデータ、インポートの語、道の語）");
    }
  }
}

/// 基の書き換え（PE/COFF の仕様の The .reloc Section）：4K のページごとの塊に、IMAGE_REL_BASED_DIR64 の項を並べ、塊を
/// 32 bit に揃える
void UefiWriter::buildBaseRelocations() {
  llvm::sort(dir64);
  for (uint64_t i = 0; i < dir64.size();) {
    uint64_t pageRva = dir64[i] & ~(baseRelocationPage - 1);
    uint64_t j = i;
    while (j < dir64.size() && (dir64[j] & ~(baseRelocationPage - 1)) == pageRva)
      ++j;
    uint64_t entries = j - i;
    uint64_t blockBytes = 8 + alignUp(entries * 2, 4);
    uint64_t at = relocBlocks.size();
    relocBlocks.resize(at + blockBytes, 0);
    write32le(relocBlocks.data() + at, static_cast<uint32_t>(pageRva));
    write32le(relocBlocks.data() + at + 4, static_cast<uint32_t>(blockBytes));
    for (uint64_t k = 0; k < entries; ++k)
      write16le(relocBlocks.data() + at + 8 + k * 2,
                static_cast<uint16_t>((IMAGE_REL_BASED_DIR64 << 12) |
                                      (dir64[i + k] - pageRva)));
    i = j;
  }
}

void UefiWriter::writeHeaders(uint8_t *b) {
  // MS-DOS の頭：識別の印と、PE の署名の位置だけを持つ
  b[0] = 'M';
  b[1] = 'Z';
  write32le(b + dosNewHeaderField, dosHeaderBytes);
  std::memcpy(b + dosHeaderBytes, PEMagic, sizeof(PEMagic));

  uint8_t *coff = b + dosHeaderBytes + sizeof(PEMagic);
  write16le(coff + 0, arch.peMachine);
  write16le(coff + 2, static_cast<uint16_t>(sections.size()));
  write16le(coff + 16, optionalFixedBytes + dataDirectoryCount * dataDirectoryBytes);
  write16le(coff + 18, IMAGE_FILE_EXECUTABLE_IMAGE | IMAGE_FILE_LARGE_ADDRESS_AWARE);

  uint8_t *opt = coff + coffHeaderBytes;
  uint64_t code = 0, initialized = 0, uninitialized = 0, baseOfCode = 0;
  for (const Section &s : sections) {
    if (s.characteristics & IMAGE_SCN_CNT_CODE) {
      code += s.rawBytes;
      if (!baseOfCode)
        baseOfCode = s.rva;
    } else if (s.characteristics & IMAGE_SCN_CNT_UNINITIALIZED_DATA) {
      uninitialized += alignUp(s.virtualBytes, arch.pageBytes);
    } else {
      initialized += s.rawBytes;
    }
  }
  write16le(opt + 0, PE32Header::PE32_PLUS);
  write32le(opt + 4, static_cast<uint32_t>(code));
  write32le(opt + 8, static_cast<uint32_t>(initialized));
  write32le(opt + 12, static_cast<uint32_t>(uninitialized));
  write32le(opt + 16, static_cast<uint32_t>(rvaOf(p.entry.chunk, p.entry.offset)));
  write32le(opt + 20, static_cast<uint32_t>(baseOfCode));
  write64le(opt + 24, 0); // ImageBase
  write32le(opt + 32, static_cast<uint32_t>(arch.pageBytes)); // SectionAlignment
  write32le(opt + 36, static_cast<uint32_t>(arch.pageBytes)); // FileAlignment
  write32le(opt + 56, static_cast<uint32_t>(imageBytes));
  write32le(opt + 60, static_cast<uint32_t>(headerBytes));
  write16le(opt + 68, IMAGE_SUBSYSTEM_EFI_APPLICATION);
  write16le(opt + 70, IMAGE_DLL_CHARACTERISTICS_HIGH_ENTROPY_VA |
                          IMAGE_DLL_CHARACTERISTICS_DYNAMIC_BASE |
                          IMAGE_DLL_CHARACTERISTICS_NX_COMPAT);
  write32le(opt + 108, dataDirectoryCount);
  uint8_t *dirs = opt + optionalFixedBytes;
  for (const Section &s : sections)
    if (s.name == ".reloc") {
      write32le(dirs + BASE_RELOCATION_TABLE * dataDirectoryBytes, static_cast<uint32_t>(s.rva));
      write32le(dirs + BASE_RELOCATION_TABLE * dataDirectoryBytes + 4,
                static_cast<uint32_t>(s.virtualBytes));
    }

  uint8_t *sh = dirs + dataDirectoryCount * dataDirectoryBytes;
  for (const Section &s : sections) {
    std::memcpy(sh, s.name.data(), std::min<size_t>(s.name.size(), COFF::NameSize));
    write32le(sh + 8, static_cast<uint32_t>(s.virtualBytes));
    write32le(sh + 12, static_cast<uint32_t>(s.rva));
    write32le(sh + 16, static_cast<uint32_t>(s.rawBytes));
    write32le(sh + 20, static_cast<uint32_t>(s.fileOffset));
    write32le(sh + 36, s.characteristics);
    sh += sectionHeaderBytes;
  }
}

void UefiWriter::run() {
  if (!check())
    return;
  layout();
  if (errorCount())
    return;
  image.assign(imageBytes, 0);
  for (const Section &s : sections)
    if (s.characteristics & IMAGE_SCN_CNT_CODE)
      std::memset(image.data() + s.rva, arch.codeFill, s.virtualBytes);
  for (const Section &s : sections)
    for (Chunk *c : s.chunks) {
      if (!c->data.empty())
        std::memcpy(image.data() + c->piece->position, c->data.data(), c->data.size());
      applyRelocations(*c);
    }
  if (errorCount())
    return;
  buildBaseRelocations();
  if (!relocBlocks.empty()) {
    Section reloc;
    reloc.name = ".reloc";
    reloc.characteristics =
        IMAGE_SCN_CNT_INITIALIZED_DATA | IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_DISCARDABLE;
    reloc.rva = imageBytes;
    reloc.virtualBytes = relocBlocks.size();
    reloc.rawBytes = alignUp(relocBlocks.size(), arch.pageBytes);
    imageBytes += reloc.rawBytes;
    image.resize(imageBytes, 0);
    std::memcpy(image.data() + reloc.rva, relocBlocks.data(), relocBlocks.size());
    sections.push_back(reloc);
  }
  // PE32+ の RVA と大きさの欄は 32 bit（PE/COFF の仕様）
  if (imageBytes > UINT32_MAX) {
    error("UEFI のアプリケーションが 4 GiB を超え、PE32+ の 32 bit の欄に入らない");
    return;
  }
  // ファイルには、頭と、中身を持つ区画だけを、FileAlignment（ページ）に揃えて続ける
  uint64_t fileBytes = headerBytes;
  for (Section &s : sections)
    if (s.rawBytes) {
      s.fileOffset = fileBytes;
      fileBytes += s.rawBytes;
    }
  std::vector<uint8_t> out(fileBytes, 0);
  // 区画の頭の数は .reloc を入れて数えてある。.reloc が無ければ、その分は 0 のまま残る
  writeHeaders(out.data());
  for (const Section &s : sections)
    if (s.rawBytes)
      std::memcpy(out.data() + s.fileOffset, image.data() + s.rva,
                  std::min(s.rawBytes, imageBytes - s.rva));
  writeFile(ctx.arg.out, out);
}

} // namespace

void writeUefi() { UefiWriter(*ctx.partitions.front()).run(); }

} // namespace lld::nos
