//===- Uefi.cpp -------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Uefi.h"
#include "Config.h"
#include "InputFiles.h"
#include "Symbols.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/FileOutputBuffer.h"
#include <algorithm>
#include <cstring>
#include <limits>
#include <vector>

using namespace llvm;
using namespace llvm::support::endian;

namespace lld::nos {

namespace {

constexpr uint64_t kUefiImageBase = 0x0000000140000000ULL;
constexpr uint32_t kSectionAlign = 0x1000;
constexpr uint32_t kFileAlign = 0x200;

constexpr uint16_t kDosMagic = 0x5A4D;               // "MZ"
constexpr uint32_t kPeSignature = 0x00004550;        // "PE\0\0"
constexpr uint16_t kMachineAmd64 = 0x8664;           // IMAGE_FILE_MACHINE_AMD64
constexpr uint16_t kPe32PlusMagic = 0x020B;          // PE32+
constexpr uint16_t kSubsystemEfiApp = 10;            // IMAGE_SUBSYSTEM_EFI_APPLICATION
constexpr uint16_t kCoffCharacteristics = 0x0022;    // EXECUTABLE_IMAGE | LARGE_ADDRESS_AWARE
constexpr uint16_t kDllCharacteristics = 0x0160;     // HIGH_ENTROPY_VA | DYNAMIC_BASE | NX_COMPAT

constexpr uint32_t kSecCode = 0x60000020;            // CNT_CODE | MEM_EXECUTE | MEM_READ
constexpr uint32_t kSecRdata = 0x40000040;           // CNT_INITIALIZED_DATA | MEM_READ
constexpr uint32_t kSecData = 0xC0000040;            // CNT_INITIALIZED_DATA | MEM_READ | MEM_WRITE
constexpr uint32_t kSecBss = 0xC0000080;             // CNT_UNINITIALIZED_DATA | MEM_READ | MEM_WRITE
constexpr uint32_t kSecReloc = 0x42000040;           // CNT_INITIALIZED_DATA | MEM_DISCARDABLE | MEM_READ

constexpr uint16_t kRelBasedAbsolute = 0;
constexpr uint16_t kRelBasedDir64 = 10;

constexpr uint32_t kDosHeaderSize = 64;
constexpr uint32_t kPeSigSize = 4;
constexpr uint32_t kCoffHeaderSize = 20;
constexpr uint32_t kOptHeaderSize = 240;
constexpr uint32_t kSectionHeaderSize = 40;

struct PeSection {
  char name[8] = {};
  uint32_t virtualSize = 0;
  uint32_t rva = 0;
  uint32_t rawSize = 0;
  uint32_t rawOffset = 0;
  uint32_t characteristics = 0;
};

bool fitsUint32(uint64_t v) {
  return v <= std::numeric_limits<uint32_t>::max();
}

bool fitsInt32(int64_t v) {
  return v >= std::numeric_limits<int32_t>::min() &&
         v <= std::numeric_limits<int32_t>::max();
}

bool resolveTargetRva(const ObjectFile *obj, uint64_t symIdx, uint64_t &outRva,
                      StringRef &outName) {
  if (symIdx == NOS_NO_INDEX)
    return false;
  const ObjSymbol &raw = obj->rawSymbols[static_cast<size_t>(symIdx)];
  outName = raw.name;
  if (raw.scope == NOS_SCOPE_LOCAL) {
    if ((raw.flags & NOS_SYM_DEFINED) == 0)
      return false;
    const InputChunk &c = obj->chunks[static_cast<size_t>(raw.chunk)];
    outRva = c.outputOffset + raw.offset;
    return true;
  }
  const Symbol *sym = obj->resolvedSymbols[static_cast<size_t>(symIdx)];
  if (!sym || !sym->isDefined() || !sym->chunk)
    return false;
  outRva = sym->chunk->outputOffset + sym->offset;
  return true;
}

std::vector<uint8_t> buildBaseRelocTable(std::vector<uint32_t> &rvas) {
  std::sort(rvas.begin(), rvas.end());
  rvas.erase(std::unique(rvas.begin(), rvas.end()), rvas.end());

  std::vector<uint8_t> out;
  size_t i = 0;
  while (i < rvas.size()) {
    uint32_t pageRva = rvas[i] & ~0xFFFu;
    size_t j = i + 1;
    while (j < rvas.size() && (rvas[j] & ~0xFFFu) == pageRva)
      ++j;

    size_t count = j - i;
    size_t paddedCount = (count + 1) & ~size_t(1);
    uint32_t blockSize = static_cast<uint32_t>(8 + paddedCount * 2);

    size_t base = out.size();
    out.resize(base + blockSize, 0);
    write32le(out.data() + base + 0, pageRva);
    write32le(out.data() + base + 4, blockSize);
    for (size_t k = 0; k < count; ++k) {
      uint16_t entry = static_cast<uint16_t>((kRelBasedDir64 << 12) |
                                             (rvas[i + k] & 0xFFFu));
      write16le(out.data() + base + 8 + k * 2, entry);
    }
    if (count & 1) {
      write16le(out.data() + base + 8 + count * 2, kRelBasedAbsolute);
    }
    i = j;
  }
  return out;
}

} // namespace

void writeUefiImage() {
  if (!ctx.libraryFiles.empty()) {
    error("--kind=uefi does not support .NLIB/.NKRN imports");
    return;
  }

  std::vector<InputChunk *> textChunks;
  std::vector<InputChunk *> rdataChunks;
  std::vector<InputChunk *> dataChunks;
  std::vector<InputChunk *> zeroChunks;

  for (ObjectFile *obj : ctx.objectFiles) {
    for (InputChunk &c : obj->chunks) {
      if (!c.live || c.discarded)
        continue;
      switch (c.kind) {
      case NOS_CHUNK_CODE:
        textChunks.push_back(&c);
        break;
      case NOS_CHUNK_CONSTANT:
        rdataChunks.push_back(&c);
        break;
      case NOS_CHUNK_DATA:
        dataChunks.push_back(&c);
        break;
      case NOS_CHUNK_ZERO:
        zeroChunks.push_back(&c);
        break;
      case NOS_CHUNK_THREAD_DATA:
      case NOS_CHUNK_THREAD_ZERO:
        error(obj->path + ": thread-local storage is not supported in --kind=uefi");
        return;
      case NOS_CHUNK_CONSTRUCTORS:
      case NOS_CHUNK_UNWIND:
      case NOS_CHUNK_ATTACHED:
        // Not part of PE32+ UEFI executable image.
        break;
      default:
        error(obj->path + ": unsupported chunk kind " + Twine(c.kind) +
              " for --kind=uefi");
        return;
      }
    }
  }

  auto layoutChunks = [](const std::vector<InputChunk *> &chunks,
                         uint64_t &sizeOut) -> bool {
    uint64_t cur = 0;
    for (InputChunk *c : chunks) {
      if (!checkedAlignTo(cur, c->align, cur))
        return false;
      c->regionRelOffset = cur;
      if (!checkedAdd(cur, c->size, cur))
        return false;
    }
    sizeOut = cur;
    return true;
  };

  uint64_t textBytes = 0;
  uint64_t rdataBytes = 0;
  uint64_t dataInitBytes = 0;
  uint64_t dataTotalBytes = 0;

  if (!layoutChunks(textChunks, textBytes) ||
      !layoutChunks(rdataChunks, rdataBytes) ||
      !layoutChunks(dataChunks, dataInitBytes)) {
    error("section layout overflow in --kind=uefi");
    return;
  }

  dataTotalBytes = dataInitBytes;
  for (InputChunk *c : zeroChunks) {
    if (!checkedAlignTo(dataTotalBytes, c->align, dataTotalBytes)) {
      error("BSS layout overflow in --kind=uefi");
      return;
    }
    c->regionRelOffset = dataTotalBytes;
    if (!checkedAdd(dataTotalBytes, c->size, dataTotalBytes)) {
      error("BSS layout overflow in --kind=uefi");
      return;
    }
  }

  // Assign RVAs starting at kSectionAlign (0x1000).
  uint64_t rvaCursor = kSectionAlign;

  bool hasText = textBytes > 0;
  bool hasRdata = rdataBytes > 0;
  bool hasData = dataTotalBytes > 0;

  PeSection textSec{};
  PeSection rdataSec{};
  PeSection dataSec{};
  PeSection relocSec{};

  if (hasText) {
    std::memcpy(textSec.name, ".text", 5);
    textSec.rva = static_cast<uint32_t>(rvaCursor);
    textSec.virtualSize = static_cast<uint32_t>(textBytes);
    textSec.characteristics = kSecCode;
    for (InputChunk *c : textChunks)
      c->outputOffset = rvaCursor + c->regionRelOffset;
    rvaCursor = alignToU64(rvaCursor + textBytes, kSectionAlign);
  }

  if (hasRdata) {
    std::memcpy(rdataSec.name, ".rdata", 6);
    rdataSec.rva = static_cast<uint32_t>(rvaCursor);
    rdataSec.virtualSize = static_cast<uint32_t>(rdataBytes);
    rdataSec.characteristics = kSecRdata;
    for (InputChunk *c : rdataChunks)
      c->outputOffset = rvaCursor + c->regionRelOffset;
    rvaCursor = alignToU64(rvaCursor + rdataBytes, kSectionAlign);
  }

  if (hasData) {
    std::memcpy(dataSec.name, ".data", 5);
    dataSec.rva = static_cast<uint32_t>(rvaCursor);
    dataSec.virtualSize = static_cast<uint32_t>(dataTotalBytes);
    dataSec.characteristics = dataInitBytes > 0 ? kSecData : kSecBss;
    for (InputChunk *c : dataChunks)
      c->outputOffset = rvaCursor + c->regionRelOffset;
    for (InputChunk *c : zeroChunks)
      c->outputOffset = rvaCursor + c->regionRelOffset;
    rvaCursor = alignToU64(rvaCursor + dataTotalBytes, kSectionAlign);
  }

  // Collect all 64-bit base relocation RVAs (ABSOLUTE64 and HEADER64).
  std::vector<uint32_t> baseRelocRvas;
  auto collectRelocs = [&](const std::vector<InputChunk *> &chunks) -> bool {
    for (const InputChunk *c : chunks) {
      for (const nos_relocation &r : c->relocs) {
        if (r.kind == NOS_RELOC_ABSOLUTE64 || r.kind == NOS_RELOC_HEADER64) {
          uint64_t siteRva = c->outputOffset + r.offset;
          if (!fitsUint32(siteRva)) {
            error("UEFI relocation RVA exceeds 32-bit PE32+ limit");
            return false;
          }
          baseRelocRvas.push_back(static_cast<uint32_t>(siteRva));
        }
      }
    }
    return true;
  };
  if (!collectRelocs(textChunks) || !collectRelocs(rdataChunks) ||
      !collectRelocs(dataChunks))
    return;

  std::vector<uint8_t> relocTable = buildBaseRelocTable(baseRelocRvas);
  bool hasReloc = !relocTable.empty();

  if (hasReloc) {
    std::memcpy(relocSec.name, ".reloc", 6);
    relocSec.rva = static_cast<uint32_t>(rvaCursor);
    relocSec.virtualSize = static_cast<uint32_t>(relocTable.size());
    relocSec.characteristics = kSecReloc;
    rvaCursor = alignToU64(rvaCursor + relocTable.size(), kSectionAlign);
  }

  if (!fitsUint32(rvaCursor)) {
    error("UEFI PE32+ image size exceeds 4 GiB limit");
    return;
  }
  const uint32_t sizeOfImage = static_cast<uint32_t>(rvaCursor);

  // Build ordered section list and compute file offsets.
  std::vector<PeSection *> sections;
  if (hasText)
    sections.push_back(&textSec);
  if (hasRdata)
    sections.push_back(&rdataSec);
  if (hasData)
    sections.push_back(&dataSec);
  if (hasReloc)
    sections.push_back(&relocSec);

  const uint32_t headersEnd =
      kDosHeaderSize + kPeSigSize + kCoffHeaderSize + kOptHeaderSize +
      static_cast<uint32_t>(sections.size()) * kSectionHeaderSize;
  const uint32_t sizeOfHeaders =
      static_cast<uint32_t>(alignToU64(headersEnd, kFileAlign));
  if (sizeOfHeaders > kSectionAlign) {
    error("UEFI PE32+ headers exceed section alignment");
    return;
  }

  uint64_t fileCursor = sizeOfHeaders;
  if (hasText) {
    textSec.rawOffset = static_cast<uint32_t>(fileCursor);
    textSec.rawSize = static_cast<uint32_t>(alignToU64(textBytes, kFileAlign));
    fileCursor += textSec.rawSize;
  }
  if (hasRdata) {
    rdataSec.rawOffset = static_cast<uint32_t>(fileCursor);
    rdataSec.rawSize = static_cast<uint32_t>(alignToU64(rdataBytes, kFileAlign));
    fileCursor += rdataSec.rawSize;
  }
  if (hasData) {
    if (dataInitBytes > 0) {
      dataSec.rawOffset = static_cast<uint32_t>(fileCursor);
      dataSec.rawSize =
          static_cast<uint32_t>(alignToU64(dataInitBytes, kFileAlign));
      fileCursor += dataSec.rawSize;
    } else {
      dataSec.rawOffset = 0;
      dataSec.rawSize = 0;
    }
  }
  if (hasReloc) {
    relocSec.rawOffset = static_cast<uint32_t>(fileCursor);
    relocSec.rawSize =
        static_cast<uint32_t>(alignToU64(relocTable.size(), kFileAlign));
    fileCursor += relocSec.rawSize;
  }

  // Resolve entry point RVA.
  bool entryAmbiguous = false;
  const Symbol *entrySym =
      ctx.symtab->findUniqueDefined(ctx.arg.entrySym, entryAmbiguous);
  if (entryAmbiguous) {
    error("UEFI entry symbol '" + ctx.arg.entrySym +
          "' is ambiguous: multiple definitions with different calling shapes exist");
    return;
  }
  if (!entrySym || !entrySym->isDefined() || !entrySym->chunk) {
    error("UEFI entry symbol '" + ctx.arg.entrySym + "' is not defined");
    return;
  }
  const uint64_t entryRva64 = entrySym->chunk->outputOffset + entrySym->offset;
  if (!fitsUint32(entryRva64)) {
    error("UEFI entry RVA exceeds 32-bit PE32+ limit");
    return;
  }
  const uint32_t entryRva = static_cast<uint32_t>(entryRva64);

  Expected<std::unique_ptr<FileOutputBuffer>> bufOrErr =
      FileOutputBuffer::create(ctx.arg.outFile, static_cast<size_t>(fileCursor));
  if (!bufOrErr) {
    error("cannot open output file " + ctx.arg.outFile + ": " +
          llvm::toString(bufOrErr.takeError()));
    return;
  }
  std::unique_ptr<FileOutputBuffer> buffer = std::move(*bufOrErr);
  uint8_t *out = buffer->getBufferStart();
  std::memset(out, 0, static_cast<size_t>(fileCursor));

  // 1. DOS Header (64 bytes).
  write16le(out + 0x00, kDosMagic);
  write32le(out + 0x3C, kDosHeaderSize);

  // 2. PE Signature (4 bytes).
  write32le(out + 0x40, kPeSignature);

  // 3. COFF File Header (20 bytes at 0x44).
  uint8_t *coff = out + 0x44;
  write16le(coff + 0, kMachineAmd64);
  write16le(coff + 2, static_cast<uint16_t>(sections.size()));
  write32le(coff + 4, 0); // TimeDateStamp
  write32le(coff + 8, 0); // PointerToSymbolTable
  write32le(coff + 12, 0); // NumberOfSymbols
  write16le(coff + 16, kOptHeaderSize);
  write16le(coff + 18, kCoffCharacteristics);

  // 4. PE32+ Optional Header (240 bytes at 0x58).
  uint8_t *opt = out + 0x58;
  uint32_t sizeOfInitData =
      rdataSec.rawSize + (dataInitBytes > 0 ? dataSec.rawSize : 0) +
      relocSec.rawSize;
  uint32_t sizeOfUninitData = 0;
  if (hasData && dataTotalBytes > dataInitBytes) {
    sizeOfUninitData = static_cast<uint32_t>(
        alignToU64(dataTotalBytes - dataInitBytes, kFileAlign));
  }

  write16le(opt + 0, kPe32PlusMagic);
  opt[2] = 1; // MajorLinkerVersion
  opt[3] = 0; // MinorLinkerVersion
  write32le(opt + 4, textSec.rawSize);
  write32le(opt + 8, sizeOfInitData);
  write32le(opt + 12, sizeOfUninitData);
  write32le(opt + 16, entryRva);
  write32le(opt + 20, hasText ? textSec.rva : 0);

  write64le(opt + 24, kUefiImageBase);
  write32le(opt + 32, kSectionAlign);
  write32le(opt + 36, kFileAlign);
  // OS / Image / Subsystem / Win32 versions remain 0.
  write32le(opt + 56, sizeOfImage);
  write32le(opt + 60, sizeOfHeaders);
  write32le(opt + 64, 0); // CheckSum
  write16le(opt + 68, kSubsystemEfiApp);
  write16le(opt + 70, kDllCharacteristics);
  // Stack/Heap reserve/commit and LoaderFlags remain 0.
  write32le(opt + 108, 16); // NumberOfRvaAndSizes

  if (hasReloc) {
    // DataDirectory[5] = IMAGE_DIRECTORY_ENTRY_BASERELOC.
    write32le(opt + 112 + 5 * 8 + 0, relocSec.rva);
    write32le(opt + 112 + 5 * 8 + 4, static_cast<uint32_t>(relocTable.size()));
  }

  // 5. Section Headers (40 bytes each at 0x148).
  uint8_t *sh = out + 0x148;
  for (size_t i = 0; i < sections.size(); ++i) {
    const PeSection *s = sections[i];
    uint8_t *p = sh + i * kSectionHeaderSize;
    std::memcpy(p + 0, s->name, 8);
    write32le(p + 8, s->virtualSize);
    write32le(p + 12, s->rva);
    write32le(p + 16, s->rawSize);
    write32le(p + 20, s->rawOffset);
    write32le(p + 36, s->characteristics);
  }

  // 6. Copy section payloads and apply relocations.
  auto copyAndRelocate = [&](const std::vector<InputChunk *> &chunks,
                             uint32_t secRawOff) {
    for (const InputChunk *c : chunks) {
      if (c->size > 0) {
        std::memcpy(out + secRawOff + c->regionRelOffset, c->data.data(),
                    static_cast<size_t>(c->size));
      }
      const ObjectFile *obj = c->file;
      for (const nos_relocation &r : c->relocs) {
        uint8_t *loc = out + secRawOff + c->regionRelOffset + r.offset;
        const uint64_t siteRva = c->outputOffset + r.offset;
        const int64_t addend = static_cast<int64_t>(r.addend);

        switch (r.kind) {
        case NOS_RELOC_ABSOLUTE64: {
          uint64_t targetRva = 0;
          StringRef name;
          if (!resolveTargetRva(obj, r.symbol, targetRva, name)) {
            error(obj->path + ": unresolved UEFI ABSOLUTE64 target '" + name +
                  "'");
            continue;
          }
          uint64_t val = static_cast<uint64_t>(
              static_cast<int64_t>(kUefiImageBase + targetRva) + addend);
          write64le(loc, val);
          break;
        }
        case NOS_RELOC_HEADER64: {
          uint64_t val = static_cast<uint64_t>(
              static_cast<int64_t>(kUefiImageBase) + addend);
          write64le(loc, val);
          break;
        }
        case NOS_RELOC_IMAGE64: {
          uint64_t targetRva = 0;
          StringRef name;
          if (!resolveTargetRva(obj, r.symbol, targetRva, name)) {
            error(obj->path + ": unresolved UEFI IMAGE64 target '" + name +
                  "'");
            continue;
          }
          uint64_t val =
              static_cast<uint64_t>(static_cast<int64_t>(targetRva) + addend);
          write64le(loc, val);
          break;
        }
        case NOS_RELOC_RELATIVE32: {
          uint64_t targetRva = 0;
          StringRef name;
          if (!resolveTargetRva(obj, r.symbol, targetRva, name)) {
            error(obj->path + ": unresolved UEFI RELATIVE32 target '" + name +
                  "'");
            continue;
          }
          int64_t val = static_cast<int64_t>(targetRva) + addend -
                        static_cast<int64_t>(siteRva + 4);
          if (!fitsInt32(val)) {
            error(obj->path + ": UEFI RELATIVE32 overflow for '" + name + "'");
            continue;
          }
          write32le(loc, static_cast<uint32_t>(static_cast<int32_t>(val)));
          break;
        }
        case NOS_RELOC_RELATIVE64: {
          uint64_t targetRva = 0;
          StringRef name;
          if (!resolveTargetRva(obj, r.symbol, targetRva, name)) {
            error(obj->path + ": unresolved UEFI RELATIVE64 target '" + name +
                  "'");
            continue;
          }
          int64_t val = static_cast<int64_t>(targetRva) + addend -
                        static_cast<int64_t>(siteRva);
          write64le(loc, static_cast<uint64_t>(val));
          break;
        }
        default:
          error(obj->path + ": relocation kind " + Twine(r.kind) +
                " is not supported in --kind=uefi");
          break;
        }
      }
    }
  };

  if (hasText)
    copyAndRelocate(textChunks, textSec.rawOffset);
  if (hasRdata)
    copyAndRelocate(rdataChunks, rdataSec.rawOffset);
  if (hasData && dataInitBytes > 0)
    copyAndRelocate(dataChunks, dataSec.rawOffset);
  if (hasReloc)
    std::memcpy(out + relocSec.rawOffset, relocTable.data(), relocTable.size());

  if (errorCount() > 0)
    return;

  if (Error e = buffer->commit())
    error("failed to write " + ctx.arg.outFile + ": " +
          llvm::toString(std::move(e)));
}

} // namespace lld::nos
