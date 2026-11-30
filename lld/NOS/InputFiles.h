//===- InputFiles.h ---------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_INPUTFILES_H
#define LLD_NOS_INPUTFILES_H

#include "Config.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/Support/MemoryBufferRef.h"
#include <cstdint>
#include <vector>

namespace lld::nos {

class ObjectFile;
class Symbol;

struct InputChunk {
  ObjectFile *file = nullptr;
  uint64_t index = 0;
  uint64_t kind = 0;  // NOS_CHUNK_*
  uint64_t flags = 0; // NOS_CHUNK_*
  uint64_t unit = 0;
  uint64_t align = 1;
  uint64_t size = 0;
  uint64_t priority = NOS_NO_INDEX;
  ArrayRef<uint8_t> data;
  ArrayRef<nos_relocation> relocs;
  StringRef name; // Used by NOS_CHUNK_ATTACHED

  // Linker state.
  bool discarded = false;
  bool live = false;
  bool hasBoundFixup = false;       // Contains ABSOLUTE64 or HEADER64
  bool hasThreadIndexReloc = false; // Contains THREAD_INDEX_RELATIVE32
  std::vector<InputChunk *> unwindChunks;

  // Assigned during layout.
  uint64_t regionRelOffset = 0; // Offset within region or TLS block
  uint64_t outputOffset = 0;    // Final image offset or UEFI RVA
};

struct ObjSymbol {
  StringRef name;
  StringRef shape;
  uint64_t scope = NOS_SCOPE_LOCAL;
  uint64_t flags = 0;
  uint64_t chunk = NOS_NO_INDEX;
  uint64_t offset = 0;
  uint64_t size = 0;
  uint64_t importIndex = NOS_NO_INDEX;
};

struct ObjImport {
  StringRef library;
  uint64_t flags = 0;
};

class ObjectFile {
public:
  ObjectFile(StringRef path, MemoryBufferRef mb) : path(path), mb(mb) {}

  bool parse();

  StringRef path;
  MemoryBufferRef mb;
  uint64_t fileIndex = 0;
  uint64_t unitCount = 0;
  StringRef strings;
  std::vector<uint64_t> features;
  std::vector<InputChunk> chunks;
  std::vector<ObjSymbol> rawSymbols;
  std::vector<ObjImport> rawImports;
  std::vector<nos_relocation> relocations;

  // Parallel to rawSymbols: non-null for NOS_SCOPE_IMAGE symbols.
  std::vector<Symbol *> resolvedSymbols;

  // Chunks grouped by translation unit (0 .. unitCount - 1).
  std::vector<std::vector<InputChunk *>> unitChunks;
  std::vector<bool> unitLive;
};

enum class ExportMatch {
  None,
  Matched,
  ShapeMismatch,
  Ambiguous,
};

class LibraryFile {
public:
  LibraryFile(StringRef path, MemoryBufferRef mb) : path(path), mb(mb) {}

  bool parse();
  bool hasExport(StringRef name) const { return exports.contains(name); }
  ExportMatch matchExport(StringRef name, StringRef shape) const;

  StringRef path;
  MemoryBufferRef mb;
  uint64_t kind = 0; // NOS_KIND_LIBRARY or NOS_KIND_KERNEL
  StringRef imageName;
  // Union of EXPORTS and FORWARDS: name -> deduplicated list of calling shapes.
  // An empty StringRef entry denotes an unshaped export (shape_bytes == 0).
  llvm::StringMap<llvm::SmallVector<StringRef, 1>> exports;

private:
  void addExport(StringRef name, StringRef shape);
};

// Returns byte width patched by a NOS_RELOC_* kind, or 0 if invalid.
uint64_t relocWidth(uint64_t kind);

// Read and parse a positional input file (.NOBJ, .NLIB, or .NKRN).
void addInputFile(StringRef path);

} // namespace lld::nos

#endif
