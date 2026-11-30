//===- lib/MC/NOSObjectWriter.cpp - .NOBJ Object File Writer --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Emits 64-bit Nocturne .NOBJ object files matching docs/nos.md §5 and
// llvm/BinaryFormat/nos.h.
//
//===----------------------------------------------------------------------===//

#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCNOSObjectWriter.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCSectionNOS.h"
#include "llvm/MC/MCSymbolNOS.h"
#include "llvm/MC/MCValue.h"
#include "llvm/Support/Alignment.h"
#include "llvm/Support/EndianStream.h"
#include "llvm/Support/raw_ostream.h"
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

using namespace llvm;

namespace {

struct NOSRelocEntry {
  uint64_t Offset;
  const MCSymbolNOS *Symbol; // nullptr for THREAD_INDEX_RELATIVE32
  uint64_t Kind;             // NOS_RELOC_*
  uint64_t Addend;
};

class NOSStringPool {
  SmallVector<char, 0> Data;
  DenseMap<StringRef, uint64_t> Index;

public:
  std::pair<uint64_t, uint64_t> add(StringRef S) {
    if (S.empty())
      return {0, 0};
    auto It = Index.find(S);
    if (It != Index.end())
      return {It->second, S.size()};
    uint64_t Off = Data.size();
    Data.append(S.begin(), S.end());
    // Re-key with persistent StringRef? Data may reallocate, so store key
    // backed by S (MCContext symbol/section names outlive writeObject()).
    Index.try_emplace(S, Off);
    return {Off, S.size()};
  }

  ArrayRef<char> bytes() const { return Data; }
  uint64_t size() const { return Data.size(); }
};

class NOSShapePool {
  SmallVector<char, 0> Data;
  DenseMap<StringRef, uint64_t> Index;

public:
  std::pair<uint64_t, uint64_t> add(StringRef S) {
    if (S.empty())
      return {0, 0};
    assert((S.size() & 7) == 0 &&
           "NOS calling-shape seal must be a multiple of 8 bytes");
    auto It = Index.find(S);
    if (It != Index.end())
      return {It->second, S.size()};
    assert((Data.size() & 7) == 0 && "NOS shape pool must stay 8-byte aligned");
    uint64_t Off = Data.size();
    Data.append(S.begin(), S.end());
    Index.try_emplace(S, Off);
    return {Off, S.size()};
  }

  ArrayRef<char> bytes() const { return Data; }
  uint64_t size() const { return Data.size(); }
};

class NOSObjectWriter final : public MCObjectWriter {
  std::unique_ptr<MCNOSObjectTargetWriter> TargetObjectWriter;
  raw_pwrite_stream &OS;
  DenseMap<const MCSectionNOS *, std::vector<NOSRelocEntry>> Relocations;

public:
  NOSObjectWriter(std::unique_ptr<MCNOSObjectTargetWriter> MOTW,
                  raw_pwrite_stream &OS)
      : TargetObjectWriter(std::move(MOTW)), OS(OS) {}

  void setAssembler(MCAssembler *A) override {
    MCObjectWriter::setAssembler(A);
    if (TargetObjectWriter)
      TargetObjectWriter->setAssembler(A);
  }

  void reset() override {
    Relocations.clear();
    MCObjectWriter::reset();
  }

  void recordRelocation(const MCFragment &F, const MCFixup &Fixup,
                        MCValue Target, uint64_t &FixedValue) override;

  uint64_t writeObject() override;
};

} // end anonymous namespace

void NOSObjectWriter::recordRelocation(const MCFragment &F,
                                       const MCFixup &Fixup, MCValue Target,
                                       uint64_t &FixedValue) {
  const auto &FixupSec = static_cast<const MCSectionNOS &>(*F.getParent());
  uint64_t FixupOffset = Asm->getFragmentOffset(F) + Fixup.getOffset();
  bool IsPCRel = Fixup.isPCRel();
  int64_t Addend = Target.getConstant();

  const MCSymbol *SubSym = Target.getSubSym();
  if (SubSym) {
    if (IsPCRel) {
      Asm->reportError(Fixup.getLoc(),
                       "cannot subtract a symbol in a PC-relative fixup");
      return;
    }
    if (!SubSym->isInSection() || &SubSym->getSection() != &FixupSec) {
      Asm->reportError(Fixup.getLoc(),
                       "cannot represent symbol subtraction across .NOS chunks");
      return;
    }
    IsPCRel = true;
  }

  uint64_t Kind = TargetObjectWriter->getRelocKind(Fixup, Target, IsPCRel);
  if (!Kind)
    return;

  if (SubSym) {
    // Convert (Add - Sub + C) at FixupOffset into RELATIVE64 (S + A - P) or
    // RELATIVE32 (S + A - (P + 4)).
    Addend += static_cast<int64_t>(FixupOffset) -
              static_cast<int64_t>(Asm->getSymbolOffset(*SubSym));
    if (Kind != NOS_RELOC_RELATIVE64)
      Addend += 4;
  } else if (Fixup.isPCRel() && Kind != NOS_RELOC_RELATIVE64) {
    // X86AsmBackend::evaluateFixup subtracts 4 for 32-bit PC-relative fixups.
    // .NOS RELATIVE32 / IMPORT_RELATIVE32 / THREAD_INDEX_RELATIVE32 are defined
    // as Target + Addend - (Offset + 4), so restore +4 here.
    Addend += 4;
  }

  const MCSymbolNOS *Sym = nullptr;
  if (Kind != NOS_RELOC_THREAD_INDEX_RELATIVE32) {
    const MCSymbol *BaseSym = Target.getAddSym();
    if (!BaseSym) {
      Asm->reportError(Fixup.getLoc(), "relocation requires a target symbol");
      return;
    }

    // Unwrap equated/variable symbols (aliases).
    while (BaseSym->isVariable()) {
      MCValue V;
      if (!BaseSym->getVariableValue()->evaluateAsRelocatable(V, Asm) ||
          !V.getAddSym() || V.getSubSym() || V.getSpecifier()) {
        Asm->reportError(Fixup.getLoc(),
                         "unsupported variable symbol in .NOS relocation");
        return;
      }
      Addend += V.getConstant();
      BaseSym = V.getAddSym();
    }

    Sym = static_cast<const MCSymbolNOS *>(BaseSym);
    if (Sym->isTemporary() && Sym->isInSection()) {
      Addend += static_cast<int64_t>(Asm->getSymbolOffset(*Sym));
      Sym = static_cast<const MCSymbolNOS *>(
          Sym->getSection().getBeginSymbol());
    }

    Sym->setUsedInReloc();
    Asm->registerSymbol(*Sym);
  }

  Relocations[&FixupSec].push_back(
      NOSRelocEntry{FixupOffset, Sym, Kind, static_cast<uint64_t>(Addend)});
  FixedValue = 0;
}

uint64_t NOSObjectWriter::writeObject() {
  const uint64_t StartOffset = OS.tell();
  support::endian::Writer W(OS, llvm::endianness::little);

  // Resolve defined symbols (including non-temporary aliases) to see which
  // sections have symbols defined in them.
  struct ResolvedSym {
    const MCSymbolNOS *Sym;
    const MCSectionNOS *Sec; // nullptr if undefined
    uint64_t Offset;
  };
  SmallVector<ResolvedSym, 64> CandidateSyms;
  DenseSet<const MCSectionNOS *> SectionsWithSyms;

  auto resolveSym = [&](const MCSymbolNOS &Sym, const MCSectionNOS *&OutSec,
                        uint64_t &OutOff) {
    if (Sym.isInSection()) {
      OutSec = static_cast<const MCSectionNOS *>(&Sym.getSection());
      OutOff = Asm->getSymbolOffset(Sym);
      return;
    }
    if (Sym.isVariable()) {
      MCValue V;
      if (Sym.getVariableValue()->evaluateAsRelocatable(V, Asm) &&
          V.getAddSym() && !V.getSubSym() && V.getAddSym()->isInSection()) {
        OutSec =
            static_cast<const MCSectionNOS *>(&V.getAddSym()->getSection());
        OutOff = Asm->getSymbolOffset(*V.getAddSym()) + V.getConstant();
        return;
      }
    }
    OutSec = nullptr;
    OutOff = 0;
  };

  for (const MCSymbol &BaseSym : Asm->symbols()) {
    const auto &Sym = static_cast<const MCSymbolNOS &>(BaseSym);
    if (Sym.isTemporary())
      continue;
    if (Sym.isSectionSym() && !Sym.isUsedInReloc())
      continue;

    const MCSectionNOS *DefSec = nullptr;
    uint64_t DefOff = 0;
    resolveSym(Sym, DefSec, DefOff);

    if (!DefSec && !Sym.isUsedInReloc() && !Sym.isImport())
      continue;

    if (DefSec)
      SectionsWithSyms.insert(DefSec);
    CandidateSyms.push_back({&Sym, DefSec, DefOff});
  }

  // Select chunks to emit.
  SmallVector<const MCSectionNOS *, 32> EmittedSections;
  DenseMap<const MCSectionNOS *, uint64_t> ChunkIndex;

  for (const MCSection &BaseSec : *Asm) {
    const auto &Sec = static_cast<const MCSectionNOS &>(BaseSec);
    uint64_t Size = Asm->getSectionAddressSize(Sec);
    auto RelIt = Relocations.find(&Sec);
    bool HasRelocs = RelIt != Relocations.end() && !RelIt->second.empty();
    bool Keep = Size > 0 || HasRelocs || SectionsWithSyms.contains(&Sec) ||
                Sec.hasKeep() || Sec.getChunkKind() == NOS_CHUNK_ATTACHED;
    if (!Keep)
      continue;
    ChunkIndex[&Sec] = EmittedSections.size();
    EmittedSections.push_back(&Sec);
  }

  NOSStringPool Strings;
  NOSShapePool Shapes;
  SmallVector<nos_symbol, 64> Symbols;
  SmallVector<nos_obj_import, 16> Imports;
  DenseMap<const MCSymbolNOS *, uint64_t> SymbolIndex;

  for (const ResolvedSym &RS : CandidateSyms) {
    const MCSymbolNOS &Sym = *RS.Sym;
    const bool Defined = RS.Sec != nullptr;
    uint64_t ChunkIdx = NOS_NO_INDEX;
    if (Defined) {
      auto It = ChunkIndex.find(RS.Sec);
      if (It == ChunkIndex.end())
        continue;
      ChunkIdx = It->second;
    }

    auto [NameOff, NameBytes] = Strings.add(Sym.getName());
    StringRef RawShape = Sym.getShape();
    if ((RawShape.size() & 7) != 0) {
      Asm->reportError(SMLoc(), "symbol '" + Sym.getName() +
                                    "' has shape length not a multiple of 8");
      RawShape = {};
    }
    auto [ShapeOff, ShapeBytes] = Shapes.add(RawShape);

    uint64_t Scope = NOS_SCOPE_LOCAL;
    if (!Defined || Sym.isExport() || Sym.isImport() || Sym.isRepeatable())
      Scope = NOS_SCOPE_IMAGE;
    else if (Sym.isSectionSym())
      Scope = NOS_SCOPE_LOCAL;
    else if (Sym.isScopeSet())
      Scope = Sym.getScope();

    uint64_t Flags = Sym.getNOSFlags();
    if (Defined) {
      Flags |= NOS_SYM_DEFINED;
      Flags &= ~NOS_SYM_IMPORT;
      if (Scope == NOS_SCOPE_IMAGE && RS.Sec->getComdatSym() != nullptr)
        Flags |= NOS_SYM_REPEATABLE;
      uint64_t CK = RS.Sec->getChunkKind();
      if (CK == NOS_CHUNK_THREAD_DATA || CK == NOS_CHUNK_THREAD_ZERO)
        Flags |= NOS_SYM_THREAD;
    } else {
      Flags &= ~(NOS_SYM_DEFINED | NOS_SYM_EXPORT);
    }

    uint64_t ImportIdx = NOS_NO_INDEX;
    if (!Defined && (Flags & NOS_SYM_IMPORT)) {
      StringRef Lib = Sym.getImportLibrary();
      if (Lib.empty()) {
        Asm->reportError(SMLoc(), "import symbol '" + Sym.getName() +
                                      "' has an empty library name");
        Flags &= ~NOS_SYM_IMPORT;
      } else {
        auto [LibOff, LibBytes] = Strings.add(Lib);
        ImportIdx = Imports.size();
        nos_obj_import Imp{};
        Imp.library = LibOff;
        Imp.library_bytes = LibBytes;
        Imp.flags = Sym.getImportFlags();
        Imports.push_back(Imp);
      }
    }

    uint64_t SymSize = Sym.getSize();
    if (SymSize == 0 && Sym.getSizeExpr()) {
      int64_t Val = 0;
      if (Sym.getSizeExpr()->evaluateAsAbsolute(Val, *Asm) && Val >= 0)
        SymSize = static_cast<uint64_t>(Val);
    }

    SymbolIndex[&Sym] = Symbols.size();
    nos_symbol OutSym{};
    OutSym.name = NameOff;
    OutSym.name_bytes = NameBytes;
    OutSym.shape = ShapeOff;
    OutSym.shape_bytes = ShapeBytes;
    OutSym.scope = Scope;
    OutSym.flags = Flags;
    OutSym.chunk = ChunkIdx;
    OutSym.offset = Defined ? RS.Offset : 0;
    OutSym.size = SymSize;
    OutSym.import_index = ImportIdx;
    Symbols.push_back(OutSym);
  }

  // Build chunk headers and flattened relocation array.
  SmallVector<nos_chunk, 32> Chunks;
  SmallVector<nos_relocation, 64> FlatRelocs;
  Chunks.reserve(EmittedSections.size());

  for (const MCSectionNOS *Sec : EmittedSections) {
    uint64_t RelocFirst = FlatRelocs.size();
    if (auto It = Relocations.find(Sec); It != Relocations.end()) {
      for (const NOSRelocEntry &R : It->second) {
        uint64_t SymIdx = NOS_NO_INDEX;
        if (R.Symbol) {
          auto SIt = SymbolIndex.find(R.Symbol);
          assert(SIt != SymbolIndex.end() &&
                 "relocation target symbol missing from symbol table");
          SymIdx = SIt->second;
        }
        nos_relocation OutRel{};
        OutRel.offset = R.Offset;
        OutRel.symbol = SymIdx;
        OutRel.kind = R.Kind;
        OutRel.addend = R.Addend;
        FlatRelocs.push_back(OutRel);
      }
    }
    uint64_t RelocCount = FlatRelocs.size() - RelocFirst;
    if (RelocCount == 0)
      RelocFirst = 0;

    uint64_t AttNameOff = 0;
    uint64_t AttNameBytes = 0;
    if (Sec->getChunkKind() == NOS_CHUNK_ATTACHED &&
        !Sec->getAttachedName().empty())
      std::tie(AttNameOff, AttNameBytes) = Strings.add(Sec->getAttachedName());

    nos_chunk C{};
    C.kind = Sec->getChunkKind();
    C.flags = Sec->getChunkFlags();
    C.unit = 0;
    C.align = std::max<uint64_t>(Sec->getAlign().value(), 1);
    C.data_offset = 0; // filled during layout below
    C.bytes = Asm->getSectionAddressSize(*Sec);
    C.reloc_first = RelocFirst;
    C.reloc_count = RelocCount;
    C.name = AttNameOff;
    C.name_bytes = AttNameBytes;
    Chunks.push_back(C);
  }

  ArrayRef<uint64_t> Features = TargetObjectWriter->getFeatures();

  // Compute file layout (all metadata tables 8-byte aligned).
  uint64_t Pos = sizeof(nos_object_head);
  auto placeTable = [&](uint64_t Bytes) -> uint64_t {
    if (Bytes == 0)
      return 0;
    Pos = alignTo(Pos, 8);
    uint64_t Off = Pos;
    Pos += Bytes;
    return Off;
  };

  uint64_t FeaturesOff = placeTable(Features.size() * sizeof(uint64_t));
  uint64_t ChunksOff = placeTable(Chunks.size() * sizeof(nos_chunk));
  uint64_t SymbolsOff = placeTable(Symbols.size() * sizeof(nos_symbol));
  uint64_t RelocsOff = placeTable(FlatRelocs.size() * sizeof(nos_relocation));
  uint64_t ImportsOff = placeTable(Imports.size() * sizeof(nos_obj_import));
  uint64_t StringsOff = placeTable(Strings.size());
  uint64_t ShapesOff = placeTable(Shapes.size());

  for (size_t I = 0; I != Chunks.size(); ++I) {
    nos_chunk &C = Chunks[I];
    if (MCSectionNOS::isChunkBss(C.kind) || C.bytes == 0) {
      C.data_offset = 0;
      continue;
    }
    uint64_t FileAlign = std::max<uint64_t>(C.align, 8);
    Pos = alignTo(Pos, FileAlign);
    C.data_offset = Pos;
    Pos += C.bytes;
  }

  auto writeZerosTo = [&](uint64_t TargetPos) {
    uint64_t Cur = OS.tell() - StartOffset;
    assert(TargetPos >= Cur && "file layout moved backwards");
    if (TargetPos > Cur)
      OS.write_zeros(TargetPos - Cur);
  };

  // 1. Write nos_object_head (184 bytes).
  W.write<uint64_t>(NOS_MAGIC_U64);
  W.write<uint64_t>(NOS_KIND_OBJECT);
  W.write<uint64_t>(TargetObjectWriter->getMachine());
  W.write<uint64_t>(sizeof(nos_object_head));
  W.write<uint64_t>(FeaturesOff);
  W.write<uint64_t>(Features.size());
  W.write<uint64_t>(1); // unit_count
  W.write<uint64_t>(StringsOff);
  W.write<uint64_t>(Strings.size());
  W.write<uint64_t>(ShapesOff);
  W.write<uint64_t>(Shapes.size());
  W.write<uint64_t>(ChunksOff);
  W.write<uint64_t>(Chunks.size());
  W.write<uint64_t>(sizeof(nos_chunk));
  W.write<uint64_t>(SymbolsOff);
  W.write<uint64_t>(Symbols.size());
  W.write<uint64_t>(sizeof(nos_symbol));
  W.write<uint64_t>(RelocsOff);
  W.write<uint64_t>(FlatRelocs.size());
  W.write<uint64_t>(sizeof(nos_relocation));
  W.write<uint64_t>(ImportsOff);
  W.write<uint64_t>(Imports.size());
  W.write<uint64_t>(sizeof(nos_obj_import));
  assert(OS.tell() - StartOffset == sizeof(nos_object_head));

  // 2. Write features[].
  if (!Features.empty()) {
    writeZerosTo(FeaturesOff);
    for (uint64_t F : Features)
      W.write<uint64_t>(F);
  }

  // 3. Write chunks[].
  if (!Chunks.empty()) {
    writeZerosTo(ChunksOff);
    for (const nos_chunk &C : Chunks) {
      W.write<uint64_t>(C.kind);
      W.write<uint64_t>(C.flags);
      W.write<uint64_t>(C.unit);
      W.write<uint64_t>(C.align);
      W.write<uint64_t>(C.data_offset);
      W.write<uint64_t>(C.bytes);
      W.write<uint64_t>(C.reloc_first);
      W.write<uint64_t>(C.reloc_count);
      W.write<uint64_t>(C.name);
      W.write<uint64_t>(C.name_bytes);
    }
  }

  // 4. Write symbols[].
  if (!Symbols.empty()) {
    writeZerosTo(SymbolsOff);
    for (const nos_symbol &S : Symbols) {
      W.write<uint64_t>(S.name);
      W.write<uint64_t>(S.name_bytes);
      W.write<uint64_t>(S.shape);
      W.write<uint64_t>(S.shape_bytes);
      W.write<uint64_t>(S.scope);
      W.write<uint64_t>(S.flags);
      W.write<uint64_t>(S.chunk);
      W.write<uint64_t>(S.offset);
      W.write<uint64_t>(S.size);
      W.write<uint64_t>(S.import_index);
    }
  }

  // 5. Write relocations[].
  if (!FlatRelocs.empty()) {
    writeZerosTo(RelocsOff);
    for (const nos_relocation &R : FlatRelocs) {
      W.write<uint64_t>(R.offset);
      W.write<uint64_t>(R.symbol);
      W.write<uint64_t>(R.kind);
      W.write<uint64_t>(R.addend);
    }
  }

  // 6. Write imports[].
  if (!Imports.empty()) {
    writeZerosTo(ImportsOff);
    for (const nos_obj_import &I : Imports) {
      W.write<uint64_t>(I.library);
      W.write<uint64_t>(I.library_bytes);
      W.write<uint64_t>(I.flags);
    }
  }

  // 7. Write UTF-8 string pool.
  if (Strings.size() > 0) {
    writeZerosTo(StringsOff);
    OS.write(Strings.bytes().data(), Strings.size());
  }

  // 8. Write 8-byte aligned shape pool.
  if (Shapes.size() > 0) {
    writeZerosTo(ShapesOff);
    OS.write(Shapes.bytes().data(), Shapes.size());
  }

  // 9. Write chunk payloads.
  for (size_t I = 0; I != EmittedSections.size(); ++I) {
    const nos_chunk &C = Chunks[I];
    if (C.data_offset == 0 || C.bytes == 0)
      continue;
    writeZerosTo(C.data_offset);
    Asm->writeSectionData(OS, EmittedSections[I]);
    assert(OS.tell() - StartOffset == C.data_offset + C.bytes);
  }

  return OS.tell() - StartOffset;
}

std::unique_ptr<MCObjectWriter>
llvm::createNOSObjectWriter(std::unique_ptr<MCNOSObjectTargetWriter> MOTW,
                            raw_pwrite_stream &OS) {
  return std::make_unique<NOSObjectWriter>(std::move(MOTW), OS);
}
