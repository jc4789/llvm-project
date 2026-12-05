//===- NOSAsmParser.cpp - .NOS Assembly Parser ----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// LLVM の統合アセンブラーの .NOS の指示：塊の切り替えと、印（docs/nos.md の
// 5.3）。印の指示は MCStreamer の同じ名前の口へそのまま渡す。
//
//   .nos_chunk "名前", 種類[, keep][, table=表][, entry_bytes=n]
//                          [, attached="添付の名前"][, unique, n]
//   .nos_export 名前[, gate]
//   .nos_import 名前, "ライブラリー"[, optional]
//   .nos_forward 名前, "転送の先"
//   .nos_path 基の名前, 道の名前, "条件"
//   .nos_assumes 名前, "機能,…"
//   .nos_table 名前, "表の名前"
//   .nos_repeatable 名前
//   .nos_shape 名前, "形の印の 16 進"
//   .nos_branch_targets
//   .nos_function 名前
//   .nos_thread 名前
//   .nos_name 名前, "名前の表に書く名前"
//   .nos_debug_function 関数の名前, 終わりの名前, "デマングルした名前"
//   .nos_debug_inline 番号, "関数の名前", "ファイル", 行, 列[, 外側の番号]
//   .nos_debug_line 関数の名前, 位置の名前, "ファイル", 行, 列[, 展開の番号]
//
//===----------------------------------------------------------------------===//

#include "common/nos.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCParser/MCAsmParser.h"
#include "llvm/MC/MCParser/MCAsmParserExtension.h"
#include "llvm/MC/MCSectionNOS.h"
#include "llvm/MC/MCStreamer.h"

using namespace llvm;

namespace {

class NOSAsmParser : public MCAsmParserExtension {
  template <bool (NOSAsmParser::*Handler)(StringRef, SMLoc)>
  void addDirectiveHandler(StringRef Directive) {
    getParser().addDirectiveHandler(
        Directive, std::make_pair(this, HandleDirective<NOSAsmParser, Handler>));
  }

  bool parseName(MCSymbol *&Symbol) {
    StringRef Name;
    if (getParser().parseIdentifier(Name))
      return TokError("名前が要る");
    Symbol = getContext().getOrCreateSymbol(Name);
    return false;
  }

  bool parseComma() { return parseToken(AsmToken::Comma, "「,」が要る"); }

  bool parseCommaString(std::string &Text) {
    if (parseComma())
      return true;
    if (getLexer().isNot(AsmToken::String))
      return TokError("\"…\" の文字列が要る");
    return getParser().parseEscapedString(Text);
  }

  bool parseCommaNumber(uint64_t &Value) {
    int64_t Number;
    SMLoc Loc = getLexer().getLoc();
    if (parseComma() || getParser().parseAbsoluteExpression(Number))
      return true;
    if (Number < 0)
      return Error(Loc, "0 以上の数が要る");
    Value = Number;
    return false;
  }

  /// `, 数` が続けばその数、続かなければ NOS_NO_INDEX。
  bool parseOptionalIndex(uint64_t &Value) {
    Value = NOS_NO_INDEX;
    if (getLexer().isNot(AsmToken::Comma))
      return false;
    return parseCommaNumber(Value);
  }

  /// `, 語` が続けば、その語が Word であることを確かめて真を返す。
  bool parseOptionalWord(StringRef Word, bool &Present) {
    Present = false;
    if (!parseOptionalToken(AsmToken::Comma))
      return false;
    StringRef Got;
    SMLoc Loc = getLexer().getLoc();
    if (getParser().parseIdentifier(Got) || Got != Word)
      return Error(Loc, "「" + Word + "」が要る");
    Present = true;
    return false;
  }

public:
  void Initialize(MCAsmParser &Parser) override {
    MCAsmParserExtension::Initialize(Parser);
    addDirectiveHandler<&NOSAsmParser::parseChunk>(".nos_chunk");
    addDirectiveHandler<&NOSAsmParser::parseExport>(".nos_export");
    addDirectiveHandler<&NOSAsmParser::parseImport>(".nos_import");
    addDirectiveHandler<&NOSAsmParser::parseForward>(".nos_forward");
    addDirectiveHandler<&NOSAsmParser::parsePath>(".nos_path");
    addDirectiveHandler<&NOSAsmParser::parseAssumes>(".nos_assumes");
    addDirectiveHandler<&NOSAsmParser::parseTable>(".nos_table");
    addDirectiveHandler<&NOSAsmParser::parseRepeatable>(".nos_repeatable");
    addDirectiveHandler<&NOSAsmParser::parseShape>(".nos_shape");
    addDirectiveHandler<&NOSAsmParser::parseBranchTargets>(
        ".nos_branch_targets");
    addDirectiveHandler<&NOSAsmParser::parseFunction>(".nos_function");
    addDirectiveHandler<&NOSAsmParser::parseThread>(".nos_thread");
    addDirectiveHandler<&NOSAsmParser::parseWrittenName>(".nos_name");
    addDirectiveHandler<&NOSAsmParser::parseDebugFunction>(
        ".nos_debug_function");
    addDirectiveHandler<&NOSAsmParser::parseDebugInline>(".nos_debug_inline");
    addDirectiveHandler<&NOSAsmParser::parseDebugLine>(".nos_debug_line");
  }

  bool parseChunk(StringRef, SMLoc) {
    std::string Name;
    if (getLexer().isNot(AsmToken::String) ||
        getParser().parseEscapedString(Name))
      return TokError("塊の \"名前\" が要る");
    if (parseComma())
      return true;
    StringRef KindName;
    SMLoc KindLoc = getLexer().getLoc();
    if (getParser().parseIdentifier(KindName))
      return Error(KindLoc, "塊の種類が要る");
    uint64_t Kind = NOS::chunkKind(KindName);
    if (!Kind)
      return Error(KindLoc, "塊の種類「" + KindName + "」は無い");

    uint64_t Flags = 0, Table = 0, EntryBytes = 0;
    std::string Attached;
    unsigned UniqueID = MCSection::NonUniqueID;
    while (parseOptionalToken(AsmToken::Comma)) {
      StringRef Option;
      SMLoc Loc = getLexer().getLoc();
      if (getParser().parseIdentifier(Option))
        return Error(Loc, "塊の指定が要る");
      if (Option == "keep") {
        Flags |= NOS_CHUNK_KEEP;
      } else if (Option == "table") {
        StringRef TableName;
        if (parseToken(AsmToken::Equal, "「=」が要る") ||
            getParser().parseIdentifier(TableName))
          return true;
        Table = NOS::chunkTable(TableName);
        if (!Table)
          return Error(Loc, "表「" + TableName + "」は表の塊になれない");
      } else if (Option == "entry_bytes") {
        int64_t Value;
        if (parseToken(AsmToken::Equal, "「=」が要る") ||
            getParser().parseAbsoluteExpression(Value))
          return true;
        if (Value <= 0)
          return Error(Loc, "1 項の大きさは正の数");
        EntryBytes = Value;
      } else if (Option == "attached") {
        if (parseToken(AsmToken::Equal, "「=」が要る") ||
            getParser().parseEscapedString(Attached))
          return true;
      } else if (Option == "unique") {
        int64_t Value;
        if (parseComma() || getParser().parseAbsoluteExpression(Value))
          return true;
        if (Value < 0 || Value >= MCSection::NonUniqueID)
          return Error(Loc, "unique の番号が範囲の外");
        UniqueID = Value;
      } else {
        return Error(Loc, "塊の指定「" + Option + "」は無い");
      }
    }
    if (parseEOL())
      return true;
    getStreamer().switchSection(getContext().getNOSSection(
        Name, Kind, Flags, Table, EntryBytes, Attached, UniqueID));
    return false;
  }

  bool parseExport(StringRef, SMLoc) {
    MCSymbol *Symbol;
    bool Gate;
    if (parseName(Symbol) || parseOptionalWord("gate", Gate) || parseEOL())
      return true;
    getStreamer().emitNOSExport(Symbol, Gate);
    return false;
  }

  bool parseImport(StringRef, SMLoc) {
    MCSymbol *Symbol;
    std::string Library;
    bool Optional;
    if (parseName(Symbol) || parseCommaString(Library) ||
        parseOptionalWord("optional", Optional) || parseEOL())
      return true;
    if (Library.empty())
      return TokError("ライブラリーの名前が空");
    getStreamer().emitNOSImport(Symbol, Library, Optional);
    return false;
  }

  bool parseForward(StringRef, SMLoc) {
    MCSymbol *Symbol;
    std::string Library;
    if (parseName(Symbol) || parseCommaString(Library) || parseEOL())
      return true;
    if (Library.empty())
      return TokError("転送の先の名前が空");
    getStreamer().emitNOSForward(Symbol, Library);
    return false;
  }

  bool parsePath(StringRef, SMLoc) {
    MCSymbol *Base, *Path;
    std::string Condition;
    if (parseName(Base) || parseComma() || parseName(Path) ||
        parseCommaString(Condition) || parseEOL())
      return true;
    getStreamer().emitNOSPath(Base, Path, Condition);
    return false;
  }

  bool parseAssumes(StringRef, SMLoc) {
    MCSymbol *Symbol;
    std::string Features;
    if (parseName(Symbol) || parseCommaString(Features) || parseEOL())
      return true;
    getStreamer().emitNOSAssumes(Symbol, Features);
    return false;
  }

  bool parseTable(StringRef, SMLoc) {
    MCSymbol *Symbol;
    std::string Table;
    if (parseName(Symbol) || parseCommaString(Table) || parseEOL())
      return true;
    getStreamer().emitNOSTable(Symbol, Table);
    return false;
  }

  bool parseRepeatable(StringRef, SMLoc) {
    MCSymbol *Symbol;
    if (parseName(Symbol) || parseEOL())
      return true;
    getStreamer().emitNOSRepeatable(Symbol);
    return false;
  }

  bool parseShape(StringRef, SMLoc) {
    MCSymbol *Symbol;
    std::string Hex;
    SMLoc Loc = getLexer().getLoc();
    if (parseName(Symbol) || parseCommaString(Hex) || parseEOL())
      return true;
    std::string Bytes;
    if (!tryGetFromHex(Hex, Bytes) || Bytes.size() % 8)
      return Error(Loc, "形の印は 8 byte の倍数の 16 進の文字列");
    getStreamer().emitNOSShape(Symbol, Bytes);
    return false;
  }

  bool parseBranchTargets(StringRef, SMLoc) {
    if (parseEOL())
      return true;
    getStreamer().emitNOSBranchTargets();
    return false;
  }

  bool parseFunction(StringRef, SMLoc) {
    MCSymbol *Symbol;
    if (parseName(Symbol) || parseEOL())
      return true;
    getStreamer().emitSymbolAttribute(Symbol, MCSA_ELF_TypeFunction);
    return false;
  }

  bool parseThread(StringRef, SMLoc) {
    MCSymbol *Symbol;
    if (parseName(Symbol) || parseEOL())
      return true;
    getStreamer().emitSymbolAttribute(Symbol, MCSA_ELF_TypeTLS);
    return false;
  }

  bool parseWrittenName(StringRef, SMLoc) {
    MCSymbol *Symbol;
    std::string Name;
    if (parseName(Symbol) || parseCommaString(Name) || parseEOL())
      return true;
    if (Name.empty())
      return TokError("名前が空");
    getStreamer().emitNOSName(Symbol, Name);
    return false;
  }

  bool parseDebugFunction(StringRef, SMLoc) {
    MCSymbol *Function, *End;
    std::string Name;
    if (parseName(Function) || parseComma() || parseName(End) ||
        parseCommaString(Name) || parseEOL())
      return true;
    getStreamer().emitNOSDebugFunction(Function, End, Name);
    return false;
  }

  bool parseDebugInline(StringRef, SMLoc) {
    int64_t Index;
    std::string Name, File;
    uint64_t Line, Column, Parent;
    SMLoc Loc = getLexer().getLoc();
    if (getParser().parseAbsoluteExpression(Index))
      return true;
    if (Index < 0)
      return Error(Loc, "展開の番号は 0 以上");
    if (parseCommaString(Name) || parseCommaString(File) ||
        parseCommaNumber(Line) || parseCommaNumber(Column) ||
        parseOptionalIndex(Parent) || parseEOL())
      return true;
    getStreamer().emitNOSDebugInline(Index, Name, File, Line, Column, Parent);
    return false;
  }

  bool parseDebugLine(StringRef, SMLoc) {
    MCSymbol *Function, *Label;
    std::string File;
    uint64_t Line, Column, Inlined;
    if (parseName(Function) || parseComma() || parseName(Label) ||
        parseCommaString(File) || parseCommaNumber(Line) ||
        parseCommaNumber(Column) || parseOptionalIndex(Inlined) || parseEOL())
      return true;
    getStreamer().emitNOSDebugLine(Function, Label, File, Line, Column,
                                   Inlined);
    return false;
  }
};

} // end anonymous namespace

namespace llvm {
MCAsmParserExtension *createNOSAsmParser() { return new NOSAsmParser; }
} // end namespace llvm
