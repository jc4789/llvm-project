//===- lib/MC/MCParser/NOSAsmParser.cpp - .NOS Assembly Parser ------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/BinaryFormat/nos.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCObjectFileInfo.h"
#include "llvm/MC/MCParser/AsmLexer.h"
#include "llvm/MC/MCParser/MCAsmParser.h"
#include "llvm/MC/MCParser/MCAsmParserExtension.h"
#include "llvm/MC/MCSectionNOS.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSymbolNOS.h"
#include <cstdint>
#include <cstring>
#include <string>

using namespace llvm;

namespace {

class NOSAsmParser : public MCAsmParserExtension {
  template <bool (NOSAsmParser::*HandlerMethod)(StringRef, SMLoc)>
  void addDirectiveHandler(StringRef Directive) {
    MCAsmParser::ExtensionDirectiveHandler Handler =
        std::make_pair(this, HandleDirective<NOSAsmParser, HandlerMethod>);
    getParser().addDirectiveHandler(Directive, Handler);
  }

  StringRef copyToContext(StringRef S) {
    if (S.empty())
      return {};
    char *Buf = static_cast<char *>(getContext().allocate(S.size(), 1));
    std::memcpy(Buf, S.data(), S.size());
    return StringRef(Buf, S.size());
  }

public:
  NOSAsmParser() { BracketExpressionsSupported = true; }

  void Initialize(MCAsmParser &Parser) override {
    MCAsmParserExtension::Initialize(Parser);

    // Nocturne-native directives.
    addDirectiveHandler<&NOSAsmParser::parseDirectiveNOSChunk>(".nos_chunk");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveNOSExport>(".nos_export");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveNOSImport>(".nos_import");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveNOSRepeatable>(
        ".nos_repeatable");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveNOSKeep>(".nos_keep");

    // Standard section & symbol directives emitted by LLVM asm printer.
    addDirectiveHandler<&NOSAsmParser::parseSectionText>(".text");
    addDirectiveHandler<&NOSAsmParser::parseSectionData>(".data");
    addDirectiveHandler<&NOSAsmParser::parseSectionBSS>(".bss");
    addDirectiveHandler<&NOSAsmParser::parseSectionROData>(".rodata");
    addDirectiveHandler<&NOSAsmParser::parseSectionDirective>(".section");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveWeak>(".weak");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveLocal>(".local");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveType>(".type");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveSize>(".size");
  }

  bool parseSectionText(StringRef, SMLoc) {
    if (parseEOL())
      return true;
    getStreamer().switchSection(getContext().getObjectFileInfo()->getTextSection());
    return false;
  }

  bool parseSectionData(StringRef, SMLoc) {
    if (parseEOL())
      return true;
    getStreamer().switchSection(getContext().getObjectFileInfo()->getDataSection());
    return false;
  }

  bool parseSectionBSS(StringRef, SMLoc) {
    if (parseEOL())
      return true;
    getStreamer().switchSection(getContext().getObjectFileInfo()->getBSSSection());
    return false;
  }

  bool parseSectionROData(StringRef, SMLoc) {
    if (parseEOL())
      return true;
    getStreamer().switchSection(
        getContext().getObjectFileInfo()->getReadOnlySection());
    return false;
  }

  /// .nos_chunk "<name>", <kind>[, keep|driver|driver_rules|kernel|forwards]
  ///            [, attached="<name>"][, comdat=<sym>][, unique, <id>]
  bool parseDirectiveNOSChunk(StringRef, SMLoc Loc) {
    std::string Name;
    if (getTok().is(AsmToken::String)) {
      if (getParser().parseEscapedString(Name))
        return true;
    } else {
      StringRef Id;
      if (getParser().parseIdentifier(Id))
        return TokError("expected chunk name");
      Name = Id.str();
    }

    if (parseToken(AsmToken::Comma, "expected ',' after chunk name"))
      return true;

    StringRef KindName;
    SMLoc KindLoc = getTok().getLoc();
    if (getParser().parseIdentifier(KindName))
      return Error(KindLoc, "expected chunk kind");
    uint64_t ChunkKind = NOS::parseChunkKind(KindName);
    if (!ChunkKind)
      return Error(KindLoc, "unknown .NOS chunk kind '" + KindName + "'");

    uint64_t ChunkFlags = 0;
    std::string AttachedName;
    const MCSymbolNOS *ComdatSym = nullptr;
    unsigned UniqueID = MCSection::NonUniqueID;

    while (parseOptionalToken(AsmToken::Comma)) {
      StringRef Opt;
      SMLoc OptLoc = getTok().getLoc();
      if (getParser().parseIdentifier(Opt))
        return Error(OptLoc, "expected chunk option");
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
          return true;
      } else if (Opt == "comdat") {
        if (parseToken(AsmToken::Equal, "expected '=' after 'comdat'"))
          return true;
        StringRef SymName;
        if (getParser().parseIdentifier(SymName))
          return TokError("expected symbol name after 'comdat='");
        ComdatSym =
            static_cast<const MCSymbolNOS *>(getContext().getOrCreateSymbol(SymName));
      } else if (Opt == "unique") {
        if (parseToken(AsmToken::Comma, "expected ',' after 'unique'"))
          return true;
        int64_t ID = 0;
        if (getParser().parseAbsoluteExpression(ID))
          return true;
        if (ID < 0)
          return Error(OptLoc, "unique ID must be non-negative");
        UniqueID = static_cast<unsigned>(ID);
      } else {
        return Error(OptLoc, "unknown .nos_chunk option '" + Opt + "'");
      }
    }

    if (parseEOL())
      return true;

    MCSectionNOS *Sec = getContext().getNOSSection(
        Name, ChunkKind, ChunkFlags, AttachedName, ComdatSym, UniqueID);
    getStreamer().switchSection(Sec);
    return false;
  }

  /// Minimal .section <name>[, "<flags>"] support for inline assembly.
  bool parseSectionDirective(StringRef, SMLoc Loc) {
    std::string Name;
    if (getTok().is(AsmToken::String)) {
      if (getParser().parseEscapedString(Name))
        return true;
    } else {
      StringRef Id;
      if (getParser().parseIdentifier(Id))
        return TokError("expected section name");
      Name = Id.str();
    }

    uint64_t ChunkKind = 0;
    uint64_t ChunkFlags = 0;
    std::string AttachedName;

    if (parseOptionalToken(AsmToken::Comma)) {
      if (getTok().is(AsmToken::String)) {
        std::string Flags;
        if (getParser().parseEscapedString(Flags))
          return true;
        bool IsExec = false, IsWrite = false, IsTLS = false;
        for (char C : Flags) {
          if (C == 'x')
            IsExec = true;
          else if (C == 'w')
            IsWrite = true;
          else if (C == 'T')
            IsTLS = true;
          else if (C == 'R')
            ChunkFlags |= NOS_CHUNK_KEEP;
        }
        if (IsExec)
          ChunkKind = NOS_CHUNK_CODE;
        else if (IsTLS)
          ChunkKind = NOS_CHUNK_THREAD_DATA;
        else if (IsWrite)
          ChunkKind = NOS_CHUNK_DATA;
        else
          ChunkKind = NOS_CHUNK_CONSTANT;
      }
      // Consume any trailing optional arguments until end of line.
      while (getTok().isNot(AsmToken::EndOfStatement))
        Lex();
    }

    if (parseEOL())
      return true;

    StringRef N(Name);
    if (N == ".nos.driver") {
      ChunkKind = NOS_CHUNK_CONSTANT;
      ChunkFlags |= NOS_CHUNK_DRIVER | NOS_CHUNK_KEEP;
    } else if (N == ".nos.driver.rules") {
      ChunkKind = NOS_CHUNK_CONSTANT;
      ChunkFlags |= NOS_CHUNK_DRIVER_RULES | NOS_CHUNK_KEEP;
    } else if (N == ".nos.kernel") {
      ChunkKind = NOS_CHUNK_CONSTANT;
      ChunkFlags |= NOS_CHUNK_KERNEL | NOS_CHUNK_KEEP;
    } else if (N == ".nos.forwards") {
      ChunkKind = NOS_CHUNK_CONSTANT;
      ChunkFlags |= NOS_CHUNK_FORWARDS | NOS_CHUNK_KEEP;
    } else if (N.starts_with(".nos.attached.")) {
      ChunkKind = NOS_CHUNK_ATTACHED;
      AttachedName = N.drop_front(sizeof(".nos.attached.") - 1).str();
      ChunkFlags |= NOS_CHUNK_KEEP;
    } else if (!ChunkKind) {
      if (N == ".text" || N.starts_with(".text."))
        ChunkKind = NOS_CHUNK_CODE;
      else if (N == ".bss" || N.starts_with(".bss."))
        ChunkKind = NOS_CHUNK_ZERO;
      else if (N == ".tdata" || N.starts_with(".tdata."))
        ChunkKind = NOS_CHUNK_THREAD_DATA;
      else if (N == ".tbss" || N.starts_with(".tbss."))
        ChunkKind = NOS_CHUNK_THREAD_ZERO;
      else if (N == ".rodata" || N.starts_with(".rodata."))
        ChunkKind = NOS_CHUNK_CONSTANT;
      else if (N == ".nos.constructors" || N == ".init_array" ||
               N.starts_with(".init_array."))
        ChunkKind = NOS_CHUNK_CONSTRUCTORS;
      else if (N == ".nos.unwind" || N == ".unwind" || N.starts_with(".unwind."))
        ChunkKind = NOS_CHUNK_UNWIND;
      else
        ChunkKind = NOS_CHUNK_DATA;
    }

    MCSectionNOS *Sec = getContext().getNOSSection(Name, ChunkKind, ChunkFlags,
                                                   AttachedName);
    getStreamer().switchSection(Sec);
    return false;
  }

  /// .nos_export <sym>[, <sym>...]
  bool parseDirectiveNOSExport(StringRef, SMLoc) {
    auto parseOne = [&]() -> bool {
      StringRef Name;
      if (getParser().parseIdentifier(Name))
        return TokError("expected symbol name in .nos_export");
      auto *Sym =
          static_cast<MCSymbolNOS *>(getContext().getOrCreateSymbol(Name));
      Sym->setExport();
      getStreamer().emitSymbolAttribute(Sym, MCSA_Global);
      return false;
    };
    return parseMany(parseOne);
  }

  /// .nos_import <sym>, "<library>"[, optional]
  bool parseDirectiveNOSImport(StringRef, SMLoc) {
    StringRef SymName;
    if (getParser().parseIdentifier(SymName))
      return TokError("expected symbol name in .nos_import");
    if (parseToken(AsmToken::Comma, "expected ',' after symbol name"))
      return true;
    std::string Lib;
    if (getParser().parseEscapedString(Lib))
      return true;

    uint64_t Flags = 0;
    if (parseOptionalToken(AsmToken::Comma)) {
      StringRef Opt;
      SMLoc OptLoc = getTok().getLoc();
      if (getParser().parseIdentifier(Opt))
        return Error(OptLoc, "expected import flag");
      if (Opt == "optional")
        Flags |= NOS_IMPORT_OPTIONAL;
      else
        return Error(OptLoc, "unknown .nos_import flag '" + Opt + "'");
    }

    if (parseEOL())
      return true;

    auto *Sym =
        static_cast<MCSymbolNOS *>(getContext().getOrCreateSymbol(SymName));
    Sym->setImport(copyToContext(Lib), Flags);
    getStreamer().emitSymbolAttribute(Sym, MCSA_Global);
    return false;
  }

  /// .nos_repeatable <sym>[, <sym>...]
  bool parseDirectiveNOSRepeatable(StringRef, SMLoc) {
    auto parseOne = [&]() -> bool {
      StringRef Name;
      if (getParser().parseIdentifier(Name))
        return TokError("expected symbol name in .nos_repeatable");
      auto *Sym =
          static_cast<MCSymbolNOS *>(getContext().getOrCreateSymbol(Name));
      Sym->setRepeatable();
      Sym->setScope(NOS_SCOPE_IMAGE);
      getStreamer().emitSymbolAttribute(Sym, MCSA_Weak);
      return false;
    };
    return parseMany(parseOne);
  }

  /// .nos_keep
  bool parseDirectiveNOSKeep(StringRef, SMLoc) {
    if (parseEOL())
      return true;
    if (auto *Sec =
            static_cast<MCSectionNOS *>(getStreamer().getCurrentSectionOnly()))
      Sec->addChunkFlags(NOS_CHUNK_KEEP);
    return false;
  }

  bool parseDirectiveWeak(StringRef Dir, SMLoc Loc) {
    return parseDirectiveNOSRepeatable(Dir, Loc);
  }

  bool parseDirectiveLocal(StringRef, SMLoc) {
    auto parseOne = [&]() -> bool {
      StringRef Name;
      if (getParser().parseIdentifier(Name))
        return TokError("expected symbol name in .local");
      MCSymbol *Sym = getContext().getOrCreateSymbol(Name);
      getStreamer().emitSymbolAttribute(Sym, MCSA_Local);
      return false;
    };
    return parseMany(parseOne);
  }

  bool parseDirectiveType(StringRef, SMLoc) {
    StringRef Name;
    if (getParser().parseIdentifier(Name))
      return TokError("expected symbol name in .type");
    if (parseToken(AsmToken::Comma, "expected ',' in .type"))
      return true;
    if (getTok().is(AsmToken::At) || getTok().is(AsmToken::Percent))
      Lex();
    StringRef Type;
    if (getParser().parseIdentifier(Type))
      return TokError("expected symbol type in .type");
    if (parseEOL())
      return true;

    MCSymbol *Sym = getContext().getOrCreateSymbol(Name);
    if (Type == "function")
      getStreamer().emitSymbolAttribute(Sym, MCSA_ELF_TypeFunction);
    else if (Type == "tls_object")
      getStreamer().emitSymbolAttribute(Sym, MCSA_ELF_TypeTLS);
    else if (Type == "object")
      getStreamer().emitSymbolAttribute(Sym, MCSA_ELF_TypeObject);
    return false;
  }

  bool parseDirectiveSize(StringRef, SMLoc) {
    StringRef Name;
    if (getParser().parseIdentifier(Name))
      return TokError("expected symbol name in .size");
    if (parseToken(AsmToken::Comma, "expected ',' in .size"))
      return true;
    const MCExpr *Expr = nullptr;
    if (getParser().parseExpression(Expr))
      return true;
    if (parseEOL())
      return true;

    MCSymbol *Sym = getContext().getOrCreateSymbol(Name);
    getStreamer().emitELFSize(Sym, Expr);
    return false;
  }
};

} // end anonymous namespace

MCAsmParserExtension *llvm::createNOSAsmParser() { return new NOSAsmParser(); }
