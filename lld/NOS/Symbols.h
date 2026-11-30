//===- Symbols.h ------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_SYMBOLS_H
#define LLD_NOS_SYMBOLS_H

#include "Config.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/BinaryFormat/nos.h"
#include <cstdint>
#include <utility>
#include <vector>

namespace lld::nos {

class ObjectFile;
struct InputChunk;

enum class SymbolState {
  Undefined,
  Defined,
  Imported,
};

struct Symbol {
  StringRef name;
  StringRef shape;
  SymbolState state = SymbolState::Undefined;
  uint64_t flags = 0; // NOS_SYM_*
  ObjectFile *file = nullptr;
  InputChunk *chunk = nullptr;
  uint64_t offset = 0;
  uint64_t size = 0;

  // Import metadata (explicit [[nocturne::import("...")]] or resolved extern).
  StringRef importLib;
  uint64_t importFlags = 0; // NOS_IMPORT_OPTIONAL
  bool explicitImport = false;

  // Liveness and synthetic slot/stub requirements.
  bool referenced = false;
  bool needsImportSlot = false; // 8-byte slot in BOUND
  bool needsJmpStub = false;    // 6-byte `jmp [rip + slot]` in CODE

  // Assigned during layout.
  uint64_t importSlotOffset = NOS_NO_INDEX;
  uint64_t jmpStubOffset = NOS_NO_INDEX;

  bool isDefined() const { return state == SymbolState::Defined; }
  bool isImported() const { return state == SymbolState::Imported; }
  bool isUndefined() const { return state == SymbolState::Undefined; }
  bool isExport() const { return (flags & NOS_SYM_EXPORT) != 0; }
  bool isRepeatable() const { return (flags & NOS_SYM_REPEATABLE) != 0; }
  bool isFunction() const { return (flags & NOS_SYM_FUNCTION) != 0; }
  bool isThread() const { return (flags & NOS_SYM_THREAD) != 0; }
};

class SymbolTable {
public:
  Symbol *intern(StringRef name, StringRef shape);
  Symbol *find(StringRef name, StringRef shape) const;
  llvm::ArrayRef<Symbol *> findByName(StringRef name) const;
  Symbol *findUniqueDefined(StringRef name, bool &ambiguous) const;

  std::vector<Symbol *> symbols;

private:
  llvm::DenseMap<std::pair<StringRef, StringRef>, Symbol *> map;
  llvm::DenseMap<StringRef, llvm::SmallVector<Symbol *, 1>> byName;
};

// Register all NOS_SCOPE_IMAGE symbols from ctx.objectFiles into ctx.symtab,
// deduplicating NOS_SYM_REPEATABLE definitions and reporting conflicts.
void registerObjectSymbols();

// Resolve live imported and unannotated undefined symbols against
// ctx.libraryFiles. Must be called after markLive().
void resolveImportsAndUndefined();

} // namespace lld::nos

#endif
