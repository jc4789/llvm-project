//===- Symbols.cpp ----------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Symbols.h"
#include "InputFiles.h"
#include "lld/Common/ErrorHandler.h"
#include "lld/Common/Memory.h"
#include "llvm/ADT/SmallVector.h"

using namespace llvm;

namespace lld::nos {

Symbol *SymbolTable::intern(StringRef name) {
  CachedHashStringRef key(name);
  auto [it, inserted] = map.try_emplace(key, nullptr);
  if (inserted) {
    auto *sym = make<Symbol>();
    sym->name = name;
    it->second = sym;
    symbols.push_back(sym);
  }
  return it->second;
}

Symbol *SymbolTable::find(StringRef name) const {
  auto it = map.find(CachedHashStringRef(name));
  return it != map.end() ? it->second : nullptr;
}

void registerObjectSymbols() {
  for (ObjectFile *obj : ctx.objectFiles) {
    for (size_t i = 0; i < obj->rawSymbols.size(); ++i) {
      const ObjSymbol &raw = obj->rawSymbols[i];
      if (raw.scope == NOS_SCOPE_LOCAL)
        continue;

      Symbol *sym = ctx.symtab->intern(raw.name);
      obj->resolvedSymbols[i] = sym;

      // Propagate semantic type flags across declarations/definitions.
      if (raw.flags & NOS_SYM_FUNCTION)
        sym->flags |= NOS_SYM_FUNCTION;
      if (raw.flags & NOS_SYM_THREAD)
        sym->flags |= NOS_SYM_THREAD;

      if (raw.flags & NOS_SYM_DEFINED) {
        InputChunk *chunk = &obj->chunks[static_cast<size_t>(raw.chunk)];
        if (sym->isImported()) {
          error("symbol '" + raw.name + "' is both defined in " + obj->path +
                " and imported from '" + sym->importLib + "' in " +
                sym->file->path);
          continue;
        }
        if (sym->isDefined()) {
          const bool oldRep = sym->isRepeatable();
          const bool newRep = (raw.flags & NOS_SYM_REPEATABLE) != 0;
          if (oldRep && newRep) {
            // Keep first repeatable definition; discard duplicate chunk.
            chunk->discarded = true;
            if (raw.flags & NOS_SYM_EXPORT)
              sym->flags |= NOS_SYM_EXPORT;
          } else if (oldRep && !newRep) {
            // Non-repeatable definition replaces repeatable definition.
            sym->chunk->discarded = true;
            sym->file = obj;
            sym->chunk = chunk;
            sym->offset = raw.offset;
            sym->size = raw.size;
            sym->flags &= ~NOS_SYM_REPEATABLE;
            sym->flags |= (raw.flags & NOS_SYM_EXPORT);
          } else if (!oldRep && newRep) {
            // Keep existing non-repeatable definition; discard repeatable copy.
            chunk->discarded = true;
            if (raw.flags & NOS_SYM_EXPORT)
              sym->flags |= NOS_SYM_EXPORT;
          } else {
            error("duplicate symbol: " + raw.name + "\n>>> defined in " +
                  sym->file->path + "\n>>> defined in " + obj->path);
          }
          continue;
        }

        sym->state = SymbolState::Defined;
        sym->file = obj;
        sym->chunk = chunk;
        sym->offset = raw.offset;
        sym->size = raw.size;
        sym->flags |= raw.flags;
      } else if (raw.flags & NOS_SYM_IMPORT) {
        const ObjImport &imp =
            obj->rawImports[static_cast<size_t>(raw.importIndex)];
        if (sym->isDefined()) {
          error("symbol '" + raw.name + "' is both defined in " +
                sym->file->path + " and imported from '" + imp.library +
                "' in " + obj->path);
          continue;
        }
        if (sym->isImported()) {
          if (sym->importLib != imp.library) {
            error("symbol '" + raw.name +
                  "' imported from conflicting libraries '" + sym->importLib +
                  "' and '" + imp.library + "'");
          } else if ((imp.flags & NOS_IMPORT_OPTIONAL) == 0) {
            // If any reference requires the import, drop OPTIONAL.
            sym->importFlags &= ~NOS_IMPORT_OPTIONAL;
          }
          continue;
        }

        sym->state = SymbolState::Imported;
        sym->file = obj;
        sym->importLib = imp.library;
        sym->importFlags = imp.flags;
        sym->explicitImport = true;
        sym->flags |= raw.flags;
      } else {
        // Unannotated extern reference.
        if (!sym->file)
          sym->file = obj;
      }
    }
  }

  // Discard UNWIND chunks whose defining CODE chunk in the same object was
  // dropped by NOS_SYM_REPEATABLE deduplication.
  for (ObjectFile *obj : ctx.objectFiles) {
    for (InputChunk &c : obj->chunks) {
      if (c.kind != NOS_CHUNK_UNWIND || c.discarded)
        continue;
      bool sawStartReloc = false;
      bool allDiscarded = true;
      for (const nos_relocation &r : c.relocs) {
        if (r.offset % sizeof(nos_unwind) != 0 || r.symbol == NOS_NO_INDEX)
          continue;
        sawStartReloc = true;
        const ObjSymbol &raw =
            obj->rawSymbols[static_cast<size_t>(r.symbol)];
        if ((raw.flags & NOS_SYM_DEFINED) != 0) {
          const InputChunk &orig =
              obj->chunks[static_cast<size_t>(raw.chunk)];
          if (!orig.discarded)
            allDiscarded = false;
        } else {
          allDiscarded = false;
        }
      }
      if (sawStartReloc && allDiscarded)
        c.discarded = true;
    }
  }
}

void resolveImportsAndUndefined() {
  for (Symbol *sym : ctx.symtab->symbols) {
    if (!sym->referenced)
      continue;
    if (sym->isDefined())
      continue;

    if (sym->isImported()) {
      const bool isOptional = (sym->importFlags & NOS_IMPORT_OPTIONAL) != 0;
      LibraryFile *targetLib = nullptr;
      for (LibraryFile *lib : ctx.libraryFiles) {
        if (lib->imageName == sym->importLib) {
          targetLib = lib;
          break;
        }
      }
      if (!targetLib) {
        if (!isOptional) {
          error("library '" + sym->importLib + "' required for import '" +
                sym->name + "' was not provided");
        }
      } else if (!targetLib->hasExport(sym->name)) {
        if (!isOptional) {
          error("symbol '" + sym->name + "' is not exported by library '" +
                sym->importLib + "' (" + targetLib->path + ")");
        }
      }

      if (sym->needsJmpStub) {
        if (!sym->isFunction()) {
          error("direct relative reference to imported data symbol '" +
                sym->name + "' from library '" + sym->importLib +
                "' is not allowed; access via import slot");
        } else {
          sym->needsImportSlot = true;
        }
      }
      continue;
    }

    // Unannotated undefined extern symbol (docs/nos.md §5.3).
    SmallVector<LibraryFile *, 4> matches;
    for (LibraryFile *lib : ctx.libraryFiles) {
      if (lib->hasExport(sym->name))
        matches.push_back(lib);
    }

    if (matches.empty()) {
      error("undefined symbol: " + sym->name +
            (sym->file ? (" (referenced by " + sym->file->path + ")")
                       : Twine()));
      continue;
    }

    if (matches.size() > 1) {
      std::string libs;
      for (size_t i = 0; i < matches.size(); ++i) {
        if (i > 0)
          libs += ", ";
        libs += matches[i]->imageName.str();
      }
      error("ambiguous symbol '" + sym->name +
            "' exported by multiple libraries: " + libs +
            "; annotate with [[nocturne::import(\"...\")]]");
      continue;
    }

    LibraryFile *lib = matches[0];
    if (!sym->isFunction()) {
      error("undefined data symbol '" + sym->name + "' from library '" +
            lib->imageName +
            "' cannot be imported without annotation; declare it with "
            "[[nocturne::import(\"" +
            lib->imageName + "\")]]");
      continue;
    }

    sym->state = SymbolState::Imported;
    sym->importLib = lib->imageName;
    sym->importFlags = 0;
    sym->explicitImport = false;
    sym->needsImportSlot = true;
    sym->needsJmpStub = true;
  }
}

} // namespace lld::nos
