//===- MarkLive.cpp ---------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MarkLive.h"
#include "Config.h"
#include "InputFiles.h"
#include "Symbols.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/SmallVector.h"

using namespace llvm;

namespace lld::nos {

namespace {

InputChunk *resolveRelocChunk(ObjectFile *obj, uint64_t symIdx) {
  const ObjSymbol &raw = obj->rawSymbols[static_cast<size_t>(symIdx)];
  if (raw.scope == NOS_SCOPE_LOCAL) {
    if ((raw.flags & NOS_SYM_DEFINED) == 0)
      return nullptr;
    return &obj->chunks[static_cast<size_t>(raw.chunk)];
  }
  Symbol *sym = obj->resolvedSymbols[static_cast<size_t>(symIdx)];
  if (!sym || !sym->isDefined())
    return nullptr;
  return sym->chunk;
}

bool chunkActivatesUnit(const InputChunk *c) {
  // ATTACHED (e.g. Rust crate metadata), FORWARDS, and UNWIND do not by
  // themselves activate a translation unit's constructors/KEEP chunks.
  if (c->kind == NOS_CHUNK_ATTACHED || c->kind == NOS_CHUNK_UNWIND)
    return false;
  if ((c->flags & NOS_CHUNK_FORWARDS) != 0)
    return false;
  return true;
}

} // namespace

void markLive() {
  // Step 1: Attach each non-discarded UNWIND chunk to the CODE chunk(s)
  // referenced by its nos_unwind.start relocation(s).
  for (ObjectFile *obj : ctx.objectFiles) {
    for (InputChunk &c : obj->chunks) {
      if (c.kind != NOS_CHUNK_UNWIND || c.discarded)
        continue;
      for (const nos_relocation &r : c.relocs) {
        if (r.offset % sizeof(nos_obj_unwind) != 0 || r.symbol == NOS_NO_INDEX)
          continue;
        InputChunk *target = resolveRelocChunk(obj, r.symbol);
        if (target && !target->discarded)
          target->unwindChunks.push_back(&c);
      }
    }
  }

  SmallVector<InputChunk *, 256> worklist;

  auto enqueue = [&](InputChunk *start) {
    if (!start || start->discarded || start->live)
      return;
    SmallVector<InputChunk *, 16> pending;
    start->live = true;
    pending.push_back(start);

    while (!pending.empty()) {
      InputChunk *c = pending.pop_back_val();
      worklist.push_back(c);

      // Activate translation unit (file, unit) so its CONSTRUCTORS and KEEP
      // chunks survive (docs/nos.md §5.1, §5.5).
      if (chunkActivatesUnit(c)) {
        ObjectFile *obj = c->file;
        size_t u = static_cast<size_t>(c->unit);
        if (!obj->unitLive[u]) {
          obj->unitLive[u] = true;
          for (InputChunk *sibling : obj->unitChunks[u]) {
            if (sibling->discarded || sibling->live)
              continue;
            if (sibling->kind == NOS_CHUNK_CONSTRUCTORS ||
                (sibling->flags & NOS_CHUNK_KEEP) != 0) {
              sibling->live = true;
              pending.push_back(sibling);
            }
          }
        }
      }

      // Pull in dependent UNWIND chunks for live CODE chunks.
      for (InputChunk *u : c->unwindChunks) {
        if (!u->discarded && !u->live) {
          u->live = true;
          pending.push_back(u);
        }
      }
    }
  };

  auto markRootSymbol = [&](StringRef name, bool required, StringRef role) {
    if (name.empty())
      return;
    bool ambiguous = false;
    Symbol *sym = ctx.symtab->findUniqueDefined(name, ambiguous);
    if (ambiguous) {
      error(role + " symbol '" + name +
            "' is ambiguous: multiple definitions with different calling shapes exist");
      return;
    }
    if (!sym || !sym->isDefined()) {
      if (required)
        error(role + " symbol '" + name + "' is not defined");
      return;
    }
    sym->referenced = true;
    enqueue(sym->chunk);
  };

  // Step 2: Seed roots.
  const bool entryRequired = ctx.arg.kind != OutputKind::Library;
  markRootSymbol(ctx.arg.entrySym, entryRequired, "entry");

  // All exported symbols are roots.
  for (Symbol *sym : ctx.symtab->symbols) {
    if (sym->isDefined() && sym->isExport() && sym->chunk &&
        !sym->chunk->discarded) {
      sym->referenced = true;
      enqueue(sym->chunk);
    }
  }

  // Special metadata chunks, ATTACHED chunks, and KEEP constructors are roots.
  for (ObjectFile *obj : ctx.objectFiles) {
    for (InputChunk &c : obj->chunks) {
      if (c.discarded)
        continue;
      const bool isSpecialTable =
          (c.flags & (NOS_CHUNK_DRIVER | NOS_CHUNK_DRIVER_RULES |
                      NOS_CHUNK_KERNEL | NOS_CHUNK_FORWARDS)) != 0;
      const bool isAttached = (c.kind == NOS_CHUNK_ATTACHED);
      const bool isKeepCtor =
          (c.kind == NOS_CHUNK_CONSTRUCTORS && (c.flags & NOS_CHUNK_KEEP) != 0);
      if (isSpecialTable || isAttached || isKeepCtor)
        enqueue(&c);
    }
  }

  // Step 3: Propagate liveness across relocations.
  while (!worklist.empty()) {
    InputChunk *c = worklist.pop_back_val();
    ObjectFile *obj = c->file;
    for (const nos_relocation &r : c->relocs) {
      if (r.symbol == NOS_NO_INDEX)
        continue;
      const ObjSymbol &raw = obj->rawSymbols[static_cast<size_t>(r.symbol)];
      if (raw.scope == NOS_SCOPE_LOCAL) {
        if ((raw.flags & NOS_SYM_DEFINED) != 0)
          enqueue(&obj->chunks[static_cast<size_t>(raw.chunk)]);
        continue;
      }

      Symbol *sym = obj->resolvedSymbols[static_cast<size_t>(r.symbol)];
      if (!sym)
        continue;
      sym->referenced = true;

      if (r.kind == NOS_RELOC_IMPORT_RELATIVE32)
        sym->needsImportSlot = true;
      else if (r.kind == NOS_RELOC_RELATIVE32 ||
               r.kind == NOS_RELOC_RELATIVE64 ||
               r.kind == NOS_RELOC_IMAGE64) {
        if (!sym->isDefined())
          sym->needsJmpStub = true;
      }

      if (sym->isDefined())
        enqueue(sym->chunk);
    }
  }
}

} // namespace lld::nos
