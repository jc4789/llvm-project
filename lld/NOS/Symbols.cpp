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
#include "llvm/ADT/StringExtras.h"

using namespace llvm;

namespace lld::nos {

namespace {

std::string formatShapeForDiag(StringRef shape) {
  if (shape.empty())
    return "<none>";
  return toHex(shape, /*LowerCase=*/true);
}

} // namespace

Symbol *SymbolTable::intern(StringRef name, StringRef shape) {
  auto [it, inserted] = map.try_emplace({name, shape}, nullptr);
  if (inserted) {
    auto *sym = make<Symbol>();
    sym->name = name;
    sym->shape = shape;
    it->second = sym;
    symbols.push_back(sym);
    byName[name].push_back(sym);
  }
  return it->second;
}

Symbol *SymbolTable::find(StringRef name, StringRef shape) const {
  auto it = map.find({name, shape});
  return it != map.end() ? it->second : nullptr;
}

ArrayRef<Symbol *> SymbolTable::findByName(StringRef name) const {
  auto it = byName.find(name);
  if (it == byName.end())
    return {};
  return it->second;
}

Symbol *SymbolTable::findUniqueDefined(StringRef name, bool &ambiguous) const {
  ambiguous = false;
  auto it = byName.find(name);
  if (it == byName.end())
    return nullptr;
  Symbol *match = nullptr;
  for (Symbol *sym : it->second) {
    if (!sym->isDefined())
      continue;
    if (match) {
      ambiguous = true;
      return nullptr;
    }
    match = sym;
  }
  return match;
}

void registerObjectSymbols() {
  // Pass 1: register all definitions and explicit imports keyed by (name, shape).
  // Distinct non-empty shapes with the same name coexist (docs/nos.md §3.4, §5.2).
  for (ObjectFile *obj : ctx.objectFiles) {
    for (size_t i = 0; i < obj->rawSymbols.size(); ++i) {
      const ObjSymbol &raw = obj->rawSymbols[i];
      if (raw.scope == NOS_SCOPE_LOCAL)
        continue;

      const bool isDef = (raw.flags & NOS_SYM_DEFINED) != 0;
      const bool isImp = (raw.flags & NOS_SYM_IMPORT) != 0;
      if (!isDef && !isImp)
        continue;

      if (isDef) {
        // Reject mixing a shaped definition and an unshaped definition of the
        // same name in the same image.
        Symbol *shapeKindConflict = nullptr;
        for (Symbol *other : ctx.symtab->findByName(raw.name)) {
          if (other->isDefined() &&
              (other->shape.empty() != raw.shape.empty())) {
            shapeKindConflict = other;
            break;
          }
        }
        if (shapeKindConflict) {
          obj->resolvedSymbols[i] = shapeKindConflict;
          error("conflicting shaped and unshaped definitions of symbol '" +
                raw.name + "'\n>>> defined in " +
                shapeKindConflict->file->path + " (shape " +
                formatShapeForDiag(shapeKindConflict->shape) +
                ")\n>>> defined in " + obj->path + " (shape " +
                formatShapeForDiag(raw.shape) + ")");
          continue;
        }
      }

      Symbol *sym = ctx.symtab->intern(raw.name, raw.shape);
      obj->resolvedSymbols[i] = sym;

      // Propagate semantic type flags across declarations/definitions.
      if (raw.flags & NOS_SYM_FUNCTION)
        sym->flags |= NOS_SYM_FUNCTION;
      if (raw.flags & NOS_SYM_THREAD)
        sym->flags |= NOS_SYM_THREAD;

      if (isDef) {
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
          } else if (oldRep != newRep) {
            error("conflicting repeatable and non-repeatable definitions of "
                  "symbol '" +
                  raw.name + "'\n>>> defined in " + sym->file->path +
                  "\n>>> defined in " + obj->path);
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
      } else {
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
      }
    }
  }

  // Pass 2: bind unannotated undefined references independently of object file
  // order (docs/nos.md §5.2):
  //  - Shaped ref matches exact (name, shape), or falls back to an unshaped
  //    definition/import of `name` (preserving the definition's empty shape).
  //  - Unshaped ref matches a unique defined/imported symbol of `name`, or
  //    remains undefined for library resolution / ambiguity diagnostics.
  for (ObjectFile *obj : ctx.objectFiles) {
    for (size_t i = 0; i < obj->rawSymbols.size(); ++i) {
      const ObjSymbol &raw = obj->rawSymbols[i];
      if (raw.scope == NOS_SCOPE_LOCAL)
        continue;
      if ((raw.flags & (NOS_SYM_DEFINED | NOS_SYM_IMPORT)) != 0)
        continue;

      Symbol *sym = nullptr;
      if (!raw.shape.empty()) {
        sym = ctx.symtab->find(raw.name, raw.shape);
        if (!sym) {
          Symbol *unshaped = ctx.symtab->find(raw.name, StringRef());
          if (unshaped && (unshaped->isDefined() || unshaped->isImported()))
            sym = unshaped;
        }
        if (!sym)
          sym = ctx.symtab->intern(raw.name, raw.shape);
      } else {
        SmallVector<Symbol *, 2> cands;
        for (Symbol *cand : ctx.symtab->findByName(raw.name)) {
          if (cand->isDefined() || cand->isImported())
            cands.push_back(cand);
        }
        if (cands.size() == 1)
          sym = cands[0];
        else
          sym = ctx.symtab->intern(raw.name, StringRef());
      }

      obj->resolvedSymbols[i] = sym;
      if (raw.flags & NOS_SYM_FUNCTION)
        sym->flags |= NOS_SYM_FUNCTION;
      if (raw.flags & NOS_SYM_THREAD)
        sym->flags |= NOS_SYM_THREAD;
      if (!sym->file)
        sym->file = obj;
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
      } else {
        ExportMatch m = targetLib->matchExport(sym->name, sym->shape);
        if (m == ExportMatch::None) {
          if (!isOptional) {
            error("symbol '" + sym->name + "' is not exported by library '" +
                  sym->importLib + "' (" + targetLib->path + ")");
          }
        } else if (m == ExportMatch::ShapeMismatch) {
          if (!isOptional) {
            error("calling shape mismatch for '" + sym->name + "' (shape " +
                  formatShapeForDiag(sym->shape) + ") imported from library '" +
                  sym->importLib + "' (" + targetLib->path + ")");
          }
        } else if (m == ExportMatch::Ambiguous) {
          error("ambiguous unshaped import of '" + sym->name +
                "' from library '" + sym->importLib + "' (" + targetLib->path +
                "): multiple exports with different calling shapes exist");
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

    // Unannotated undefined extern symbol (docs/nos.md §3.4, §5.2, §5.3).
    if (sym->shape.empty()) {
      size_t localMatches = 0;
      for (Symbol *other : ctx.symtab->findByName(sym->name)) {
        if (other->isDefined() || other->isImported())
          localMatches++;
      }
      if (localMatches > 1) {
        error("ambiguous unshaped reference to '" + sym->name + "'" +
              (sym->file ? (" (referenced by " + sym->file->path + ")")
                         : Twine()) +
              ": multiple definitions with different calling shapes exist");
        continue;
      }
    }

    SmallVector<LibraryFile *, 4> matches;
    SmallVector<LibraryFile *, 4> shapeMismatches;
    SmallVector<LibraryFile *, 4> ambiguousLibs;
    for (LibraryFile *lib : ctx.libraryFiles) {
      switch (lib->matchExport(sym->name, sym->shape)) {
      case ExportMatch::Matched:
        matches.push_back(lib);
        break;
      case ExportMatch::ShapeMismatch:
        shapeMismatches.push_back(lib);
        break;
      case ExportMatch::Ambiguous:
        ambiguousLibs.push_back(lib);
        break;
      case ExportMatch::None:
        break;
      }
    }

    if (!ambiguousLibs.empty()) {
      error("ambiguous unshaped reference to '" + sym->name + "' in library '" +
            ambiguousLibs[0]->imageName + "' (" + ambiguousLibs[0]->path +
            "): multiple exports with different calling shapes exist");
      continue;
    }

    if (matches.empty()) {
      // Check if an object in this link defines/imports the same name with a
      // different calling shape.
      Symbol *otherShapeSym = nullptr;
      for (Symbol *other : ctx.symtab->findByName(sym->name)) {
        if (other != sym && (other->isDefined() || other->isImported())) {
          otherShapeSym = other;
          break;
        }
      }
      if (otherShapeSym) {
        std::string msg = "calling shape mismatch for '" + sym->name.str() +
                          "' (referenced with shape " +
                          formatShapeForDiag(sym->shape);
        if (sym->file)
          msg += " by " + sym->file->path.str();
        msg += ", defined with shape " +
               formatShapeForDiag(otherShapeSym->shape);
        if (otherShapeSym->file)
          msg += " in " + otherShapeSym->file->path.str();
        msg += ")";
        error(msg);
        continue;
      }

      if (!shapeMismatches.empty()) {
        std::string msg = "calling shape mismatch for '" + sym->name.str() +
                          "' (shape " + formatShapeForDiag(sym->shape);
        if (sym->file)
          msg += ", referenced by " + sym->file->path.str();
        msg += "): exported with a different shape by library '" +
               shapeMismatches[0]->imageName.str() + "' (" +
               shapeMismatches[0]->path.str() + ")";
        error(msg);
        continue;
      }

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
