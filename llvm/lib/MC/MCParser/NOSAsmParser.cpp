//===- NOSAsmParser.cpp ---------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// .NOS のディレクティブ。セクションの構文は MCAsmInfoNOS.h にある。
//
//===----------------------------------------------------------------------===//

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
#include <optional>

using namespace llvm;

namespace {

class NOSAsmParser : public MCAsmParserExtension {
  template <bool (NOSAsmParser::*HandlerMethod)(StringRef, SMLoc)>
  void addDirectiveHandler(StringRef Directive) {
    MCAsmParser::ExtensionDirectiveHandler Handler =
        std::make_pair(this, HandleDirective<NOSAsmParser, HandlerMethod>);
    getParser().addDirectiveHandler(Directive, Handler);
  }

public:
  void Initialize(MCAsmParser &Parser) override {
    MCAsmParserExtension::Initialize(Parser);
    addDirectiveHandler<&NOSAsmParser::parseDirectiveSection>(".section");
    addDirectiveHandler<&NOSAsmParser::parseDirectivePushSection>(
        ".pushsection");
    addDirectiveHandler<&NOSAsmParser::parseDirectivePopSection>(".popsection");
    addDirectiveHandler<&NOSAsmParser::parseDirectivePrevious>(".previous");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveSubsection>(".subsection");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveStandardSection>(".text");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveStandardSection>(".data");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveStandardSection>(".bss");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveType>(".type");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveSize>(".size");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveContract>(
        ".nos_contract");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveSymbolAttribute>(".weak");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveSymbolAttribute>(".local");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveSymbolAttribute>(
        ".hidden");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveSymbolAttribute>(
        ".internal");
    addDirectiveHandler<&NOSAsmParser::parseDirectiveSymbolAttribute>(
        ".protected");
  }

  bool parseSectionName(std::string &Name);
  bool parseSectionArguments(SMLoc Loc);
  bool parseSubsection(const MCExpr *&Subsection);
  bool parseDirectiveSection(StringRef, SMLoc Loc);
  bool parseDirectivePushSection(StringRef, SMLoc Loc);
  bool parseDirectivePopSection(StringRef, SMLoc);
  bool parseDirectivePrevious(StringRef, SMLoc);
  bool parseDirectiveSubsection(StringRef, SMLoc);
  bool parseDirectiveStandardSection(StringRef Directive, SMLoc);
  bool parseDirectiveType(StringRef, SMLoc);
  bool parseDirectiveSize(StringRef, SMLoc);
  bool parseDirectiveContract(StringRef, SMLoc);
  bool parseDirectiveSymbolAttribute(StringRef Directive, SMLoc);
};

} // end anonymous namespace

/// 名前は引用符の文字列か、隣り合うトークンの並び（- や . を含む名前）。
bool NOSAsmParser::parseSectionName(std::string &Name) {
  if (getLexer().is(AsmToken::String))
    return getParser().parseEscapedString(Name);

  SMLoc First = getLexer().getLoc();
  size_t Size = 0;
  while (!getParser().hasPendingError() &&
         getLexer().isNot(AsmToken::Comma) &&
         getLexer().isNot(AsmToken::EndOfStatement)) {
    StringRef Token = getTok().getString();
    const char *TokenEnd = Token.end();
    Lex();
    Size = TokenEnd - First.getPointer();
    if (getTok().getLoc().getPointer() != TokenEnd)
      break;
  }
  if (Size == 0)
    return TokError("セクションの名前が要る");
  Name = std::string(First.getPointer(), Size);
  return false;
}

bool NOSAsmParser::parseSubsection(const MCExpr *&Subsection) {
  Subsection = nullptr;
  if (getLexer().isNot(AsmToken::EndOfStatement) &&
      getParser().parseExpression(Subsection))
    return true;
  return parseEOL();
}

bool NOSAsmParser::parseSectionArguments(SMLoc Loc) {
  std::string Name;
  if (parseSectionName(Name))
    return true;

  NOS::NameDefaults D = NOS::nameDefaults(Name);
  unsigned Role = D.Role, DwarfPart = D.DwarfPart;
  // ソースの順序の指定は、名前の番号（.init_array.<番号>）と priority=。
  std::optional<unsigned> Priority;
  if (D.Role == NOS_ROLE_INIT || D.Role == NOS_ROLE_FINI)
    Priority = D.Priority;
  unsigned Flags = 0, EntryBytes = 0, UniqueID = MCSection::NonUniqueID;
  MCSymbolNOS *Group = nullptr, *Parent = nullptr;

  while (parseOptionalToken(AsmToken::Comma)) {
    SMLoc AttrLoc = getLexer().getLoc();
    if (parseOptionalToken(AsmToken::At)) {
      StringRef RoleName;
      if (getParser().parseIdentifier(RoleName))
        return TokError("@ の後にセクションの役割が要る");
      Role = NOS::roleFromName(RoleName);
      if (!Role)
        return Error(AttrLoc, "知らないセクションの役割 @" + RoleName);
      continue;
    }
    StringRef Key;
    if (getParser().parseIdentifier(Key))
      return TokError("セクションの属性が要る");
    if (Key == "retain") {
      Flags |= NOS_SECTION_RETAIN;
      continue;
    }
    if (Key == "strings") {
      Flags |= NOS_SECTION_STRINGS;
      continue;
    }
    if (parseToken(AsmToken::Equal, Key + " の後に = が要る"))
      return true;
    if (Key == "group" || Key == "parent") {
      StringRef SymbolName;
      if (getParser().parseIdentifier(SymbolName))
        return TokError("シンボルの名前が要る");
      auto *S =
          static_cast<MCSymbolNOS *>(getContext().getOrCreateSymbol(SymbolName));
      (Key == "group" ? Group : Parent) = S;
      continue;
    }
    if (Key == "dwarf") {
      StringRef PartName;
      if (getParser().parseIdentifier(PartName))
        return TokError("DWARF の部分の名前が要る");
      DwarfPart = NOS::dwarfPartFromName(PartName);
      if (!DwarfPart)
        return Error(AttrLoc, "知らない DWARF の部分 " + PartName);
      continue;
    }
    int64_t Value;
    if (getParser().parseAbsoluteExpression(Value))
      return true;
    if (Value < 0 || Value > UINT32_MAX)
      return Error(AttrLoc, Key + " の値が 0 から 2^32 - 1 の外");
    if (Key == "merge") {
      Flags |= NOS_SECTION_MERGE;
      EntryBytes = Value;
    } else if (Key == "priority") {
      Priority = Value;
    } else if (Key == "unique") {
      if (Value == MCSection::NonUniqueID)
        return Error(AttrLoc, "この unique の値は使えない（固有でない印）");
      UniqueID = Value;
    } else {
      return Error(AttrLoc, "知らないセクションの属性 " + Key);
    }
  }

  if (!Role)
    return Error(Loc, "セクション " + Name +
                          " の役割は名前から決まらない（@code などで書く）");
  if (Role == NOS_ROLE_DEBUG ? !DwarfPart : DwarfPart != 0)
    return Error(Loc, "DWARF の部分を持つのは DEBUG のセクションだけで、DEBUG のセクションは必ず持つ");
  unsigned SectionPriority = 0;
  if (Role == NOS_ROLE_INIT || Role == NOS_ROLE_FINI)
    SectionPriority = Priority.value_or(NOS_PRIORITY_DEFAULT);
  if ((Flags & NOS_SECTION_STRINGS) && !(Flags & NOS_SECTION_MERGE))
    return Error(Loc, "strings には merge が要る");
  if ((Flags & NOS_SECTION_MERGE) && !EntryBytes)
    return Error(Loc, "merge には要素の大きさが要る");

  const MCExpr *Subsection;
  if (parseSubsection(Subsection))
    return true;

  MCSectionNOS *Sec =
      getContext().getNOSSection(Name, Role, Flags, EntryBytes, Group, UniqueID,
                                 Parent, SectionPriority, DwarfPart);
  if (Sec->getRole() != Role || Sec->getFlags() != Flags ||
      Sec->getEntryBytes() != EntryBytes || Sec->getParent() != Parent ||
      Sec->getPriority() != SectionPriority || Sec->getDwarfPart() != DwarfPart)
    return Error(Loc, "セクション " + Name + " の属性が前と違う");
  getStreamer().switchSection(Sec, Subsection);
  return false;
}

bool NOSAsmParser::parseDirectiveSection(StringRef, SMLoc Loc) {
  return parseSectionArguments(Loc);
}

bool NOSAsmParser::parseDirectivePushSection(StringRef, SMLoc Loc) {
  getStreamer().pushSection();
  if (parseSectionArguments(Loc)) {
    getStreamer().popSection();
    return true;
  }
  return false;
}

bool NOSAsmParser::parseDirectivePopSection(StringRef, SMLoc) {
  if (parseEOL())
    return true;
  if (!getStreamer().popSection())
    return TokError(".popsection に対応する .pushsection が無い");
  return false;
}

bool NOSAsmParser::parseDirectivePrevious(StringRef, SMLoc) {
  if (parseEOL())
    return true;
  MCSectionSubPair Previous = getStreamer().getPreviousSection();
  if (!Previous.first)
    return TokError(".previous の前のセクションが無い");
  getStreamer().switchSection(Previous.first, Previous.second);
  return false;
}

bool NOSAsmParser::parseDirectiveSubsection(StringRef, SMLoc) {
  const MCExpr *Subsection;
  if (parseSubsection(Subsection))
    return true;
  if (!Subsection)
    Subsection = MCConstantExpr::create(0, getContext());
  getStreamer().switchSection(getStreamer().getCurrentSectionOnly(),
                              Subsection);
  return false;
}

bool NOSAsmParser::parseDirectiveStandardSection(StringRef Directive, SMLoc) {
  const MCExpr *Subsection;
  if (parseSubsection(Subsection))
    return true;
  const MCObjectFileInfo &OFI = *getContext().getObjectFileInfo();
  MCSection *Sec = StringSwitch<MCSection *>(Directive)
                       .Case(".text", OFI.getTextSection())
                       .Case(".data", OFI.getDataSection())
                       .Case(".bss", OFI.getBSSSection());
  getStreamer().switchSection(Sec, Subsection);
  return false;
}

/// .type シンボル, @function | @object | @tls_object | @notype
/// （@ の代わりに % と "..." も書ける）。
bool NOSAsmParser::parseDirectiveType(StringRef, SMLoc) {
  MCSymbol *Sym;
  if (getParser().parseSymbol(Sym))
    return TokError("シンボルの名前が要る");
  parseOptionalToken(AsmToken::Comma);
  if (getLexer().is(AsmToken::At) || getLexer().is(AsmToken::Percent))
    Lex();
  SMLoc TypeLoc = getLexer().getLoc();
  StringRef Type;
  if (getParser().parseIdentifier(Type))
    return TokError("シンボルの種類が要る");
  MCSymbolAttr Attr = StringSwitch<MCSymbolAttr>(Type)
                          .Cases({"function", "STT_FUNC"}, MCSA_ELF_TypeFunction)
                          .Cases({"object", "STT_OBJECT"}, MCSA_ELF_TypeObject)
                          .Cases({"tls_object", "STT_TLS"}, MCSA_ELF_TypeTLS)
                          .Cases({"notype", "STT_NOTYPE"}, MCSA_ELF_TypeNoType)
                          .Default(MCSA_Invalid);
  if (Attr == MCSA_Invalid)
    return Error(TypeLoc, ".NOS に無いシンボルの種類 " + Type);
  if (parseEOL())
    return true;
  getStreamer().emitSymbolAttribute(Sym, Attr);
  return false;
}

bool NOSAsmParser::parseDirectiveSize(StringRef, SMLoc) {
  MCSymbol *Sym;
  if (getParser().parseSymbol(Sym))
    return TokError("シンボルの名前が要る");
  if (parseToken(AsmToken::Comma, ", が要る"))
    return true;
  const MCExpr *Expr;
  if (getParser().parseExpression(Expr) || parseEOL())
    return true;
  getStreamer().emitELFSize(Sym, Expr);
  return false;
}

/// .nos_contract シンボル, "プロバイダー", major, since
bool NOSAsmParser::parseDirectiveContract(StringRef, SMLoc) {
  MCSymbol *Sym;
  if (getParser().parseSymbol(Sym))
    return TokError("シンボルの名前が要る");
  if (parseToken(AsmToken::Comma, ", が要る"))
    return true;
  std::string Provider;
  SMLoc ProviderLoc = getLexer().getLoc();
  if (getLexer().isNot(AsmToken::String) ||
      getParser().parseEscapedString(Provider))
    return TokError("プロバイダーの名前の文字列が要る");
  if (Provider.empty())
    return Error(ProviderLoc, "プロバイダーの名前が空");
  int64_t Major, Since;
  if (parseToken(AsmToken::Comma, ", が要る") ||
      getParser().parseAbsoluteExpression(Major) ||
      parseToken(AsmToken::Comma, ", が要る") ||
      getParser().parseAbsoluteExpression(Since) || parseEOL())
    return true;
  if (Major < 0 || Major > UINT32_MAX || Since < 0 || Since > UINT32_MAX)
    return TokError("major と since は 32 bit の符号なしの数");
  getStreamer().emitNOSContract(Sym, Provider, unsigned(Major),
                                unsigned(Since));
  return false;
}

bool NOSAsmParser::parseDirectiveSymbolAttribute(StringRef Directive, SMLoc) {
  MCSymbolAttr Attr = StringSwitch<MCSymbolAttr>(Directive)
                          .Case(".weak", MCSA_Weak)
                          .Case(".local", MCSA_Local)
                          .Case(".hidden", MCSA_Hidden)
                          .Case(".internal", MCSA_Internal)
                          .Case(".protected", MCSA_Protected);
  auto parseOne = [&]() -> bool {
    MCSymbol *Sym;
    if (getParser().parseSymbol(Sym))
      return TokError("シンボルの名前が要る");
    getStreamer().emitSymbolAttribute(Sym, Attr);
    return false;
  };
  return parseMany(parseOne);
}

MCAsmParserExtension *llvm::createNOSAsmParser() { return new NOSAsmParser; }
