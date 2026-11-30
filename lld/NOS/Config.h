//===- Config.h -------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_CONFIG_H
#define LLD_NOS_CONFIG_H

#include "lld/Common/LLVM.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/Support/MemoryBufferRef.h"
#include <cassert>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace lld::nos {

class ObjectFile;
class LibraryFile;
class SymbolTable;

enum class OutputKind {
  Program, // NOS_KIND_PROGRAM (.NOS)
  Library, // NOS_KIND_LIBRARY (.NLIB)
  Driver,  // NOS_KIND_DRIVER (.NDRV)
  Kernel,  // NOS_KIND_KERNEL (.NKRN)
  Object,  // NOS_KIND_OBJECT (.NOBJ, partial link)
  Uefi,    // PE32+ EFI_APPLICATION (.EFI)
};

struct AttachedFile {
  StringRef name;
  StringRef path;
  llvm::MemoryBufferRef mb;
};

struct Config {
  OutputKind kind = OutputKind::Program;
  bool hasKind = false;
  StringRef outFile;
  StringRef imageName;
  StringRef entrySym;
  std::vector<StringRef> inputFiles;
  std::vector<std::pair<StringRef, StringRef>> attachSpecs;
};

struct Ctx {
  Config arg;
  std::vector<ObjectFile *> objectFiles;
  std::vector<LibraryFile *> libraryFiles;
  std::vector<AttachedFile> attachedFiles;
  std::unique_ptr<SymbolTable> symtab;

  Ctx();
  ~Ctx();
  void reset();
};

extern Ctx ctx;

// Safe unsigned 64-bit arithmetic helpers (docs/nos.md §9).
inline bool checkedAdd(uint64_t a, uint64_t b, uint64_t &out) {
  if (a > std::numeric_limits<uint64_t>::max() - b)
    return false;
  out = a + b;
  return true;
}

inline bool checkedMul(uint64_t a, uint64_t b, uint64_t &out) {
  if (a != 0 && b > std::numeric_limits<uint64_t>::max() / a)
    return false;
  out = a * b;
  return true;
}

inline bool isPowerOfTwo(uint64_t v) { return v != 0 && (v & (v - 1)) == 0; }

inline bool checkedAlignTo(uint64_t val, uint64_t align, uint64_t &out) {
  if (align <= 1) {
    out = val;
    return true;
  }
  uint64_t mask = align - 1;
  if (val > std::numeric_limits<uint64_t>::max() - mask)
    return false;
  out = (val + mask) & ~mask;
  return true;
}

inline uint64_t alignToU64(uint64_t val, uint64_t align) {
  if (align <= 1)
    return val;
  return (val + (align - 1)) & ~(align - 1);
}

// Unsigned-byte lexicographical comparator for UTF-8 strings (docs/nos.md §3.5).
inline bool utf8BytesLess(StringRef a, StringRef b) {
  return a.compare(b) < 0;
}

// Deduplicated UTF-8 string pool returning (offset, bytes) pairs.
class StringPool {
public:
  std::pair<uint64_t, uint64_t> add(StringRef s) {
    if (s.empty())
      return {0, 0};
    auto it = map.find(s);
    if (it != map.end())
      return {it->second, static_cast<uint64_t>(s.size())};
    uint64_t off = static_cast<uint64_t>(data.size());
    data.append(s.data(), s.size());
    map.try_emplace(s, off);
    return {off, static_cast<uint64_t>(s.size())};
  }

  StringRef bytes() const { return data; }
  uint64_t size() const { return static_cast<uint64_t>(data.size()); }
  bool empty() const { return data.empty(); }

private:
  std::string data;
  llvm::StringMap<uint64_t> map;
};

// Deduplicated 8-byte aligned shape pool (NOS_TABLE_SHAPES / nos_object_head::shapes).
class ShapePool {
public:
  std::pair<uint64_t, uint64_t> add(StringRef s) {
    if (s.empty())
      return {0, 0};
    assert((s.size() & 7) == 0 && "NOS shape length must be a multiple of 8");
    auto it = map.find(s);
    if (it != map.end())
      return {it->second, static_cast<uint64_t>(s.size())};
    assert((data.size() & 7) == 0 && "NOS shape pool must remain 8-byte aligned");
    uint64_t off = static_cast<uint64_t>(data.size());
    data.append(s.data(), s.size());
    map.try_emplace(s, off);
    return {off, static_cast<uint64_t>(s.size())};
  }

  StringRef bytes() const { return data; }
  uint64_t size() const { return static_cast<uint64_t>(data.size()); }
  bool empty() const { return data.empty(); }

private:
  std::string data;
  llvm::StringMap<uint64_t> map;
};

} // namespace lld::nos

#endif
