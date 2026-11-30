//===- NOSAsmParser.cpp - .NOS Assembly Parser Extension --------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCParser/AsmLexer.h"
#include "llvm/MC/MCParser/MCAsmParser.h"
#include "llvm/MC/MCParser/MCAsmParserExtension.h"
#include "llvm/MC/MCSectionNOS.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/Support/SMLoc.h"
#include <cstdint>
#include <string>

using namespace llvm;

namespace {

/// Pure Nocturne .NOBJ assembly parser extension (docs/nos.md §5).
/// Accepts only Nocturne directives (.nos_chunk, .nos_export, .nos_import,
/// .nos_repeatable, .nos_keep, .nos_shape) — no ELF/GAS section or weak-symbol
/// directives.
class NOSAsmParser : public MCAsmParserExtension {
  template <bool (NOSAsmParser::*HandlerMethod)(StringRef, SMLoc)>
  void addDirectiveHandler(StringRef Directive) {
    MCAsmParser::ExtensionDirectiveHandler Handler = std::make_pair(
        this, HandleDirective<NOSAsmParser, HandlerMethod>);
    getParser().addDirectiveHandler(Directive, Handler);
  }

public:
  NOSAsmParser() = default;

  void Initialize(MCAsmParser &Parser) override {
    MCAsmParserExtension::Initialize(Parser);
    addDirectiveHandler<&NOSAsmParser::ParseDirectiveNOSChunk>(".nos_chunk");
    addDirectiveHandler<&NOSAsmParser::ParseDirectiveNOSExport>(".nos_export");
    addDirectiveHandler<&NOSAsmParser::ParseDirectiveNOSImport>(".nos_import");
    addDirectiveHandler<&NOSAsmParser::ParseDirectiveNOSRepeatable>(
        ".nos_repeatable");
    addDirectiveHandler<&NOSAsmParser::ParseDirectiveNOSKeep>(".nos_keep");
    addDirectiveHandler<&NOSAsmParser::ParseDirectiveNOSShape>(".nos_shape");
  }

  /// .nos_chunk "name", <kind> [, keep | driver | driver_rules | kernel |
  ///            forwards | attached="name" | priority=<n> | unique, <id>]
  bool ParseDirectiveNOSChunk(StringRef, SMLoc) {
    std::string Name;
    if (getParser().parseEscapedString(Name))
      return TokError("expected quoted chunk label in .nos_chunk");

    if (parseToken(AsmToken::Comma, "expected ',' after chunk label"))
      return true;

    StringRef KindStr;
    SMLoc KindLoc = getLexer().getLoc();
    if (getParser().parseIdentifier(KindStr))
      return Error(KindLoc, "expected chunk kind in .nos_chunk");

    uint64_t ChunkKind = NOS::parseChunkKind(KindStr);
    if (!ChunkKind)
      return Error(KindLoc, "unknown .NOS chunk kind '" + KindStr + "'");

    uint64_t ChunkFlags = 0;
    std::string AttachedName;
    unsigned UniqueID = MCSection::NonUniqueID;
    uint64_t Priority = NOS_NO_INDEX;

    while (parseOptionalToken(AsmToken::Comma)) {
      StringRef Opt;
      SMLoc OptLoc = getLexer().getLoc();
      if (getParser().parseIdentifier(Opt))
        return Error(OptLoc, "expected option in .nos_chunk");

      if (Opt == "keep") {
        ChunkFlags |= NOS_CHUNK_KEEP;
      } else if (Opt == "driver") {
        ChunkFlags |= NOS_CHUNK_DRIVER;
      } else if (Opt == "driver_rules") {
        ChunkFlags |= NOS_CHUNK_DRIVER_RULES;
      } else if (Opt == "kernel") {
        ChunkFlags |= NOS_CHUNK_KERNEL;
      } else if (Opt == "forwards") {
        ChunkFlags |= NOS_CHUNK_FORWARDS;
      } else if (Opt == "attached") {
        if (parseToken(AsmToken::Equal, "expected '=' after 'attached'"))
          return true;
        if (getParser().parseEscapedString(AttachedName))
          return TokError("expected quoted name after 'attached='");
      } else if (Opt == "priority") {
        if (parseToken(AsmToken::Equal, "expected '=' after 'priority'"))
          return true;
        int64_t Val = 0;
        if (getParser().parseAbsoluteExpression(Val) || Val < 0)
          return TokError("expected non-negative priority after 'priority='");
        Priority = static_cast<uint64_t>(Val);
      } else if (Opt == "unique") {
        if (parseToken(AsmToken::Comma, "expected ',' after 'unique'"))
          return true;
        int64_t Val = 0;
        if (getParser().parseAbsoluteExpression(Val) || Val < 0)
          return TokError("expected non-negative unique ID in .nos_chunk");
        UniqueID = static_cast<unsigned>(Val);
      } else {
        return Error(OptLoc, "unknown .nos_chunk option '" + Opt + "'");
      }
    }

    if (parseEOL())
      return true;

    MCSectionNOS *Sec = getContext().getNOSSection(
        Name, ChunkKind, ChunkFlags, AttachedName, /*ComdatSym=*/nullptr,
        UniqueID);
    if (Priority != NOS_NO_INDEX)
      Sec->setPriority(Priority);
    getStreamer().switchSection(Sec);
    return false;
  }

  /// .nos_export <symbol>
  bool ParseDirectiveNOSExport(StringRef, SMLoc) {
    StringRef Name;
    if (getParser().parseIdentifier(Name))
      return TokError("expected symbol name in .nos_export");
    if (parseEOL())
      return true;
    MCSymbol *Sym = getContext().getOrCreateSymbol(Name);
    getStreamer().emitNOSExport(Sym);
    return false;
  }

  /// .nos_import <symbol>, "<library>" [, optional]
  bool ParseDirectiveNOSImport(StringRef, SMLoc) {
    StringRef Name;
    if (getParser().parseIdentifier(Name))
      return TokError("expected symbol name in .nos_import");
    if (parseToken(AsmToken::Comma, "expected ',' after symbol name"))
      return true;
    std::string Lib;
    if (getParser().parseEscapedString(Lib) || Lib.empty())
      return TokError("expected non-empty library name string in .nos_import");

    uint64_t Flags = 0;
    if (parseOptionalToken(AsmToken::Comma)) {
      StringRef Opt;
      SMLoc OptLoc = getLexer().getLoc();
      if (getParser().parseIdentifier(Opt) || Opt != "optional")
        return Error(OptLoc, "expected 'optional' in .nos_import");
      Flags |= NOS_IMPORT_OPTIONAL;
    }
    if (parseEOL())
      return true;

    MCSymbol *Sym = getContext().getOrCreateSymbol(Name);
    getStreamer().emitNOSImport(Sym, Lib, Flags);
    return false;
  }

  /// .nos_repeatable <symbol>
  bool ParseDirectiveNOSRepeatable(StringRef, SMLoc) {
    StringRef Name;
    if (getParser().parseIdentifier(Name))
      return TokError("expected symbol name in .nos_repeatable");
    if (parseEOL())
      return true;
    MCSymbol *Sym = getContext().getOrCreateSymbol(Name);
    getStreamer().emitNOSRepeatable(Sym);
    return false;
  }

  /// .nos_keep (marks the current chunk with NOS_CHUNK_KEEP)
  bool ParseDirectiveNOSKeep(StringRef, SMLoc) {
    if (parseEOL())
      return true;
    getStreamer().emitNOSKeep();
    return false;
  }

  /// .nos_shape <symbol>, "<hex>"
  bool ParseDirectiveNOSShape(StringRef, SMLoc) {
    StringRef Name;
    if (getParser().parseIdentifier(Name))
      return TokError("expected symbol name in .nos_shape");
    if (parseToken(AsmToken::Comma, "expected ',' after symbol name"))
      return true;
    SMLoc HexLoc = getLexer().getLoc();
    std::string HexStr;
    if (getParser().parseEscapedString(HexStr))
      return TokError("expected hex string in .nos_shape");
    if (HexStr.size() % 2 != 0)
      return Error(HexLoc, "expected even-length hex string in .nos_shape");
    std::string Bytes;
    if (!tryGetFromHex(HexStr, Bytes))
      return Error(HexLoc, "invalid hex digit in .nos_shape");
    if ((Bytes.size() & 7) != 0)
      return Error(HexLoc,
                   ".nos_shape byte length must be a multiple of 8 bytes");
    if (parseEOL())
      return true;

    MCSymbol *Sym = getContext().getOrCreateSymbol(Name);
    getStreamer().emitNOSShape(Sym, Bytes);
    return false;
  }
};

} // end anonymous namespace

namespace llvm {

MCAsmParserExtension *createNOSAsmParser() { return new NOSAsmParser; }

} // end namespace llvm
