//===--- NocturneDiagnosticPrinter.cpp - 構造化した診断の受け手 -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/Frontend/NocturneDiagnosticPrinter.h"
#include "clang/Basic/DiagnosticOptions.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Frontend/DiagnosticRenderer.h"
#include "clang/Lex/Lexer.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/raw_ostream.h"
#include <cassert>
#include <iterator>
#include <utility>
#include <vector>

using namespace clang;
using namespace clang::nocturne;

/// 診断の場所の部分（点、範囲、直しの案、段）と、マクロの展開の注記を作る。
class StructuredDiagnosticPrinter::Renderer final : public DiagnosticRenderer {
public:
  Renderer(const LangOptions &LangOpts, DiagnosticOptions &Opts)
      : DiagnosticRenderer(LangOpts, Opts) {}

  /// \p D に場所の部分を入れ、マクロの展開の注記を \p Expansions に足す。
  void render(FullSourceLoc Loc, ArrayRef<CharSourceRange> Ranges,
              ArrayRef<FixItHint> Fixes, StructuredDiagnostic &D,
              std::vector<StructuredDiagnostic> &Expansions) {
    Main = &D;
    Notes = &Expansions;
    Current = nullptr;
    // 項は一つずつ読まれるので、段を前の診断と同じだからと省かない。
    LastIncludeLoc = SourceLocation();
    emitDiagnostic(Loc, D.Level, D.Message, Ranges, Fixes);
    Pending.clear();
  }

protected:
  /// 場所は、項の欄として emitDiagnosticMessage と emitCodeContext が入れる。
  void emitDiagnosticLoc(FullSourceLoc Loc, PresumedLoc PLoc,
                         DiagnosticsEngine::Level Level,
                         ArrayRef<CharSourceRange> Ranges) override {}

  /// 最初の文は診断そのもので、後の文はマクロの展開の注記である。
  void emitDiagnosticMessage(FullSourceLoc Loc, PresumedLoc PLoc,
                             DiagnosticsEngine::Level Level, StringRef Message,
                             ArrayRef<CharSourceRange> Ranges,
                             DiagOrStoredDiag) override {
    if (!Current) {
      Current = Main;
    } else {
      StructuredDiagnostic &Note = Notes->emplace_back();
      Note.Level = Level;
      Note.Message = Message.str();
      Current = &Note;
    }
    Current->Context = std::move(Pending);
    Pending.clear();
    if (Loc.isInvalid())
      return;

    Current->Where = point(Loc, PLoc);
    SmallVector<CharSourceRange, 4> Mapped;
    mapDiagnosticRanges(Loc, Ranges, Mapped);
    for (const CharSourceRange &R : Mapped)
      if (std::optional<SourceSpan> S = span(Loc.getManager(), R))
        Current->Ranges.push_back(std::move(*S));
  }

  /// \p Hints は、ファイルの位置にまとめた直しの案である。
  void emitCodeContext(FullSourceLoc Loc, DiagnosticsEngine::Level,
                       SmallVectorImpl<CharSourceRange> &,
                       ArrayRef<FixItHint> Hints) override {
    for (const FixItHint &H : Hints)
      if (std::optional<SourceSpan> S = span(Loc.getManager(), H.RemoveRange))
        Current->Fixes.push_back({std::move(*S), H.CodeToInsert});
  }

  void emitIncludeLocation(FullSourceLoc Loc, PresumedLoc PLoc) override {
    Pending.push_back({SourceContext::Kind::Include, {}, point(Loc, PLoc)});
  }

  void emitImportLocation(FullSourceLoc Loc, PresumedLoc PLoc,
                          StringRef ModuleName) override {
    Pending.push_back(
        {SourceContext::Kind::Import, ModuleName.str(), point(Loc, PLoc)});
  }

  void emitBuildingModuleLocation(FullSourceLoc Loc, PresumedLoc PLoc,
                                  StringRef ModuleName) override {
    Pending.push_back(
        {SourceContext::Kind::ModuleBuild, ModuleName.str(), point(Loc, PLoc)});
  }

private:
  /// ファイル \p FID の頭から \p Offset byte の位置。
  static std::optional<SourcePosition>
  position(const SourceManager &SM, FileID FID, unsigned Offset) {
    bool BufferInvalid = false, LineInvalid = false;
    StringRef Buffer = SM.getBufferData(FID, &BufferInvalid);
    if (BufferInvalid || Offset > Buffer.size())
      return std::nullopt;
    unsigned Line = SM.getLineNumber(FID, Offset, &LineInvalid);
    if (LineInvalid)
      return std::nullopt;

    // 列は、行の頭からの UTF-8 の符号点の数（続きの byte でない byte の数）。
    // 行の区切りは、ソースマネージャーの行の表と同じ CR、LF、CR LF。ファイルの
    // 頭の BOM は列に数えない（SARIF 2.1.0 の 3.30.2）。
    StringRef Before = Buffer.take_front(Offset);
    size_t LineEnd = Before.find_last_of("\r\n");
    if (LineEnd != StringRef::npos)
      Before = Before.drop_front(LineEnd + 1);
    else
      Before.consume_front("\xEF\xBB\xBF");
    uint64_t CodePoints = llvm::count_if(Before, [](char C) {
      return (static_cast<unsigned char>(C) & 0xC0) != 0x80;
    });
    return SourcePosition{Line, CodePoints + 1, Offset};
  }

  /// 点 \p Loc。\p Presumed は行の指示を読んだ位置。
  std::optional<SourcePoint> point(FullSourceLoc Loc, PresumedLoc Presumed) {
    if (Loc.isInvalid())
      return std::nullopt;
    const SourceManager &SM = Loc.getManager();
    PresumedLoc Physical = SM.getPresumedLoc(Loc, /*UseLineDirectives=*/false);
    auto [FID, Offset] = SM.getDecomposedExpansionLoc(Loc);
    std::optional<SourcePosition> At = position(SM, FID, Offset);
    if (Physical.isInvalid() || !At)
      return std::nullopt;

    SourcePoint P;
    P.File = displayFilename(Physical.getFilename(), SM);
    P.At = *At;
    if (Presumed.isValid() &&
        (Presumed.getLine() != Physical.getLine() ||
         StringRef(Presumed.getFilename()) != Physical.getFilename())) {
      P.PresumedFile = displayFilename(Presumed.getFilename(), SM);
      P.PresumedLine = Presumed.getLine();
    }
    return P;
  }

  /// ファイルの中の範囲 \p R。マクロの中の範囲と、ファイルをまたぐ範囲は無い。
  std::optional<SourceSpan> span(const SourceManager &SM, CharSourceRange R) {
    if (R.isInvalid() || R.getBegin().isMacroID() || R.getEnd().isMacroID())
      return std::nullopt;
    auto [BeginFID, BeginOffset] = SM.getDecomposedLoc(R.getBegin());
    auto [EndFID, EndOffset] = SM.getDecomposedLoc(R.getEnd());
    if (BeginFID != EndFID)
      return std::nullopt;
    if (R.isTokenRange())
      EndOffset += Lexer::MeasureTokenLength(R.getEnd(), SM, LangOpts);

    PresumedLoc Physical =
        SM.getPresumedLoc(R.getBegin(), /*UseLineDirectives=*/false);
    std::optional<SourcePosition> Begin = position(SM, BeginFID, BeginOffset);
    std::optional<SourcePosition> End = position(SM, EndFID, EndOffset);
    if (Physical.isInvalid() || !Begin || !End)
      return std::nullopt;
    return SourceSpan{displayFilename(Physical.getFilename(), SM), *Begin,
                      *End};
  }

  StructuredDiagnostic *Main = nullptr;
  std::vector<StructuredDiagnostic> *Notes = nullptr;
  /// 今の文を受ける診断か注記。
  StructuredDiagnostic *Current = nullptr;
  /// 次の文の前に出た段。
  std::vector<SourceContext> Pending;
};

StructuredDiagnosticPrinter::StructuredDiagnosticPrinter(
    DiagnosticOptions &Opts)
    : Opts(Opts), OS(&llvm::errs()), Frame(documentFrame(Opts.getFormat())) {
  if (!Opts.NocturneDiagnosticsFile.empty()) {
    auto Out = std::make_unique<llvm::raw_fd_ostream>(
        Opts.NocturneDiagnosticsFile, OpenError, llvm::sys::fs::OF_None);
    if (!OpenError) {
      File = std::move(Out);
      OS = File.get();
      // 標準エラーには、ほかの物も書くので戻らない。
      Rewrites = File->supportsSeeking();
    }
  }

  *OS << Frame.Head;
  Closed = Frame.Head.size();
  if (Rewrites)
    *OS << Frame.Tail;
  OS->flush();
  checkOutput();
}

StructuredDiagnosticPrinter::~StructuredDiagnosticPrinter() {
  closeOpen();
  if (!Rewrites && !Failed) {
    *OS << Frame.Tail;
    OS->flush();
  }
  checkOutput();
}

void StructuredDiagnosticPrinter::BeginSourceFile(const LangOptions &LangOpts,
                                                  const Preprocessor *) {
  Render = std::make_unique<Renderer>(LangOpts, Opts);
}

void StructuredDiagnosticPrinter::EndSourceFile() { Render.reset(); }

void StructuredDiagnosticPrinter::HandleDiagnostic(
    DiagnosticsEngine::Level Level, const Diagnostic &Info) {
  DiagnosticConsumer::HandleDiagnostic(Level, Info);

  StructuredDiagnostic D = describe(Level, Info);
  std::vector<StructuredDiagnostic> Expansions;
  if (Info.getLocation().isValid()) {
    assert(Info.hasSourceManager() &&
           "場所を持つ診断はソースマネージャーを持つ");
    assert(Render && "場所を持つ診断はソースファイルの処理の中でだけ出る");
    Render->render(FullSourceLoc(Info.getLocation(), Info.getSourceManager()),
                   Info.getRanges(), Info.getFixItHints(), D, Expansions);
  }

  if (Level == DiagnosticsEngine::Note && Open) {
    Open->Notes.push_back(std::move(D));
  } else {
    closeOpen();
    Open = std::move(D);
  }
  Open->Notes.insert(Open->Notes.end(),
                     std::make_move_iterator(Expansions.begin()),
                     std::make_move_iterator(Expansions.end()));
  writeOpen();
}

void StructuredDiagnosticPrinter::writeOpen() {
  OpenText = HasClosed ? ",\n" : "\n";
  llvm::raw_string_ostream Text(OpenText);
  Text << toItem(Opts.getFormat(), *Open);
  if (!Rewrites || Failed)
    return;
  // 項は注記を足すたびに長くなり、次の項はその後に続くので、文書は縮まない。
  OS->seek(Closed);
  *OS << OpenText << Frame.Tail;
  OS->flush();
  checkOutput();
}

void StructuredDiagnosticPrinter::closeOpen() {
  if (!Open)
    return;
  if (!Rewrites && !Failed) {
    *OS << OpenText;
    OS->flush();
    checkOutput();
  }
  Closed += OpenText.size();
  HasClosed = true;
  Open.reset();
  OpenText.clear();
}

void StructuredDiagnosticPrinter::checkOutput() {
  if (Failed || !OS->has_error())
    return;
  OS->clear_error();
  Failed = true;
  ++NumErrors;
}
