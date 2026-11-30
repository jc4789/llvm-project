//===- Layout.h -------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_LAYOUT_H
#define LLD_NOS_LAYOUT_H

#include "Config.h"
#include "InputFiles.h"
#include "Symbols.h"
#include "llvm/BinaryFormat/nos.h"
#include <cstdint>
#include <vector>

namespace lld::nos {

enum class FixupRegion : uint8_t {
  Bound,
  DataBound,
};

struct ImportEntry {
  StringRef library;
  StringRef name;
  StringRef shape;
  uint64_t nameOff = 0;
  uint64_t nameBytes = 0;
  uint64_t shapeOff = 0;
  uint64_t shapeBytes = 0;
  FixupRegion region = FixupRegion::Bound;
  uint64_t regionRelOffset = 0;
  uint64_t targetOffset = 0; // Final image offset
  uint64_t addend = 0;
  uint64_t flags = 0;
};

struct ExportEntry {
  StringRef name;
  StringRef shape;
  const Symbol *sym = nullptr;
  uint64_t nameOff = 0;
  uint64_t nameBytes = 0;
  uint64_t shapeOff = 0;
  uint64_t shapeBytes = 0;
};

struct ForwardEntry {
  StringRef name;
  StringRef shape;
  StringRef library;
  StringRef target;
  uint64_t nameOff = 0;
  uint64_t nameBytes = 0;
  uint64_t shapeOff = 0;
  uint64_t shapeBytes = 0;
  uint64_t libOff = 0;
  uint64_t libBytes = 0;
  uint64_t targetOff = 0;
  uint64_t targetBytes = 0;
};

struct AttachedEntry {
  ArrayRef<uint8_t> data;
  uint64_t align = 8;
  uint64_t nameOff = 0;
  uint64_t nameBytes = 0;
  uint64_t fileOffset = 0; // >= imageBytes
};

struct LiveUnwindRecord {
  const InputChunk *chunk = nullptr;
  uint64_t recIdx = 0;
  uint64_t frameDescIdx = 0;
};

struct ImageLayout {
  // Union of CPU features (sorted, deduplicated).
  std::vector<uint64_t> features;

  // String table (NOS_TABLE_STRINGS) and 8-byte aligned shape pool
  // (NOS_TABLE_SHAPES).
  StringPool strings;
  ShapePool shapes;
  uint64_t imageNameOff = 0;
  uint64_t imageNameBytes = 0;

  // Live chunks partitioned into the 6 NOS image regions.
  std::vector<InputChunk *> codeChunks;
  std::vector<InputChunk *> constantChunks;
  std::vector<InputChunk *> boundChunks;
  std::vector<InputChunk *> dataChunks;
  std::vector<InputChunk *> dataBoundChunks;
  std::vector<InputChunk *> zeroChunks;

  // TLS layout.
  std::vector<InputChunk *> tlsDataChunks;
  std::vector<InputChunk *> tlsZeroChunks;
  bool hasTls = false;
  bool tlsTemplateInBound = false;
  bool needsThreadIndex = false;
  uint64_t tlsTemplateRelOffset = 0; // Relative to CONSTANT or BOUND start
  uint64_t tlsTemplateOffset = 0;    // Final image offset (0 if fileBytes == 0)
  uint64_t tlsFileBytes = 0;
  uint64_t tlsTotalBytes = 0;
  uint64_t tlsAlign = 1;
  uint64_t threadIndexRelOffset = NOS_NO_INDEX;
  uint64_t threadIndexOffset = NOS_NO_INDEX;

  // Synthetic BOUND import slots and CODE jmp stubs.
  std::vector<Symbol *> importSlotSymbols;
  std::vector<Symbol *> jmpStubSymbols;

  // Metadata chunks.
  std::vector<InputChunk *> ctorChunks;
  std::vector<InputChunk *> unwindChunks;
  std::vector<InputChunk *> driverChunks;
  std::vector<InputChunk *> driverRulesChunks;
  std::vector<InputChunk *> kernelChunks;
  std::vector<InputChunk *> forwardsChunks;
  std::vector<InputChunk *> attachedChunks;

  // Prepared table contents.
  std::vector<ImportEntry> imports;
  std::vector<nos_library> libraries;
  std::vector<ExportEntry> exports;
  std::vector<ForwardEntry> forwards;
  std::vector<AttachedEntry> attached;

  bool hasDriver = false;
  nos_driver driverEntry{};
  std::vector<uint8_t> driverRulesBytes;
  std::vector<uint8_t> kernelBytes;

  uint64_t ctorCount = 0;
  uint64_t unwindCount = 0;
  std::vector<LiveUnwindRecord> liveUnwindRecords;
  std::vector<nos_unwind_frame> unwindDescs;

  // Address fixup accounting.
  uint64_t boundAlignedFixupCount = 0;
  uint64_t dataBoundAlignedFixupCount = 0;
  uint64_t unalignedFixupCount = 0;

  // Region offsets & sizes (page-aligned).
  uint64_t constantOffset = 0;
  uint64_t constantSize = 0;
  uint64_t codeOffset = 0;
  uint64_t codeSize = 0;
  uint64_t codeContentBytes = 0;
  uint64_t boundOffset = 0;
  uint64_t boundSize = 0;
  uint64_t boundContentBytes = 0;
  uint64_t dataOffset = 0;
  uint64_t dataSize = 0;
  uint64_t dataContentBytes = 0;
  uint64_t dataBoundOffset = 0;
  uint64_t dataBoundSize = 0;
  uint64_t dataBoundContentBytes = 0;
  uint64_t zeroOffset = 0;
  uint64_t zeroSize = 0;
  uint64_t zeroContentBytes = 0;

  // Header & table directories inside CONSTANT.
  uint64_t featuresOffset = 0;
  uint64_t regionsOffset = 0;
  uint64_t tablesOffset = 0;
  std::vector<nos_region> regions;
  std::vector<nos_table> tables;

  // Table file/image offsets.
  uint64_t stringsTableOffset = 0;
  uint64_t shapesTableOffset = 0;
  uint64_t addressMapOffset = 0;
  uint64_t addressMapBytes = 0;
  uint64_t addressListOffset = 0;
  uint64_t addressListBytes = 0;
  uint64_t librariesTableOffset = 0;
  uint64_t importsTableOffset = 0;
  uint64_t exportsTableOffset = 0;
  uint64_t exportIndexTableOffset = 0;
  uint64_t forwardsTableOffset = 0;
  uint64_t threadTableOffset = 0;
  uint64_t constructorsTableOffset = 0;
  uint64_t unwindTableOffset = 0;
  uint64_t unwindDescsTableOffset = 0;
  uint64_t driverTableOffset = 0;
  uint64_t driverRulesTableOffset = 0;
  uint64_t kernelTableOffset = 0;
  uint64_t attachedTableOffset = 0;

  uint64_t imageBytes = 0; // Mapped size [0 .. imageBytes)
  uint64_t fileBytes = 0;  // Total file size including UNMAPPED tail
};

// Returns true iff the recIdx-th 80-byte record of an UNWIND chunk targets a
// live (non-discarded) CODE chunk (or has no start relocation).
bool isUnwindRecordLive(const InputChunk *c, uint64_t recIdx);

// Compute the full layout for program / library / driver / kernel images.
bool computeImageLayout(ImageLayout &layout);

} // namespace lld::nos

#endif
