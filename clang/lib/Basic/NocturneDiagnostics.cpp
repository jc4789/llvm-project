//===--- NocturneDiagnostics.cpp - 構造化した診断 -------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/Basic/NocturneDiagnostics.h"
#include "clang/Basic/DiagnosticIDs.h"
#include "clang/Basic/Sarif.h"
#include "clang/Basic/Version.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/Support/Errc.h"
#include "llvm/Support/FileOutputBuffer.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/raw_ostream.h"
#include <iterator>
#include <utility>

using namespace clang;
using namespace clang::nocturne;
namespace json = llvm::json;
using Format = DiagnosticOptions::TextDiagnosticFormat;
using Block = llvm::function_ref<void()>;

namespace {

/// 水準ごとの語。DiagnosticsEngine::Level の値で引く。
struct LevelWords {
  llvm::StringLiteral Json;
  llvm::StringLiteral Sarif;
};
constexpr LevelWords Levels[] = {
    {"", ""},               // Ignored は受け手に届かない。
    {"note", "note"},       // Note
    {"remark", "none"},     // Remark
    {"warning", "warning"}, // Warning
    {"error", "error"},     // Error
    {"fatal", "error"},     // Fatal
};
static_assert(std::size(Levels) == DiagnosticsEngine::Fatal + 1,
              "DiagnosticsEngine::Level の値ごとに語が要る");

/// 段の種類の語。SourceContext::Kind の値で引く。
constexpr llvm::StringLiteral ContextKinds[] = {"include", "import",
                                                "module-build"};
static_assert(std::size(ContextKinds) ==
                  static_cast<size_t>(SourceContext::Kind::ModuleBuild) + 1,
              "SourceContext::Kind の値ごとに語が要る");

const LevelWords &levelWords(DiagnosticsEngine::Level L) {
  assert(L != DiagnosticsEngine::Ignored && "無視した診断は受け手に届かない");
  return Levels[L];
}

llvm::StringLiteral contextKind(SourceContext::Kind K) {
  return ContextKinds[static_cast<size_t>(K)];
}

/// JSON の文字列。JSON の文字列は UTF-8 なので、合わない byte は置き換える。
json::Value text(StringRef S) {
  return json::isUTF8(S) ? json::Value(S.str()) : json::Value(json::fixUTF8(S));
}

void putText(json::Object &O, StringRef Key, StringRef S) {
  if (!S.empty())
    O[Key] = text(S);
}

template <typename T, typename Fn>
void putArray(json::Object &O, StringRef Key, const std::vector<T> &Items,
              Fn ToValue) {
  if (!Items.empty())
    O[Key] = json::Array(llvm::map_range(Items, ToValue));
}

//===----------------------------------------------------------------------===//
// JSON の形
//===----------------------------------------------------------------------===//

json::Object jsonPosition(const SourcePosition &P) {
  return json::Object{
      {"line", P.Line}, {"column", P.Column}, {"offset", P.Offset}};
}

json::Value jsonPoint(const SourcePoint &P) {
  json::Object O{{"file", text(P.File)},
                 {"line", P.At.Line},
                 {"column", P.At.Column},
                 {"offset", P.At.Offset}};
  if (P.PresumedLine)
    O["presumed"] = json::Object{{"file", text(P.PresumedFile)},
                                 {"line", P.PresumedLine}};
  return O;
}

json::Object jsonSpan(const SourceSpan &S) {
  return json::Object{{"file", text(S.File)},
                      {"begin", jsonPosition(S.Begin)},
                      {"end", jsonPosition(S.End)}};
}

json::Value jsonEdit(const SourceEdit &E) {
  json::Object O = jsonSpan(E.Removed);
  O["text"] = text(E.Inserted);
  return O;
}

json::Value jsonContext(const SourceContext &C) {
  json::Object O{{"kind", contextKind(C.How)}};
  putText(O, "module", C.Module);
  if (C.Where)
    O["location"] = jsonPoint(*C.Where);
  return O;
}

json::Value jsonDiagnostic(const StructuredDiagnostic &D) {
  json::Object O{{"level", levelWords(D.Level).Json},
                 {"message", text(D.Message)}};
  putText(O, "id", D.Id);
  putText(O, "warning", D.Warning);
  putText(O, "category", D.Category);
  if (D.Where)
    O["location"] = jsonPoint(*D.Where);
  putArray(O, "ranges", D.Ranges,
           [](const SourceSpan &S) -> json::Value { return jsonSpan(S); });
  putArray(O, "fixes", D.Fixes, jsonEdit);
  putArray(O, "context", D.Context, jsonContext);
  putArray(O, "notes", D.Notes, jsonDiagnostic);
  return O;
}

//===----------------------------------------------------------------------===//
// SARIF 2.1.0 の形
//===----------------------------------------------------------------------===//

json::Object sarifRegion(const SourcePosition &Begin,
                         const SourcePosition &End) {
  return json::Object{{"startLine", Begin.Line},
                      {"startColumn", Begin.Column},
                      {"endLine", End.Line},
                      {"endColumn", End.Column},
                      {"byteOffset", Begin.Offset},
                      {"byteLength", End.Offset - Begin.Offset}};
}

json::Object sarifArtifact(StringRef File) {
  return json::Object{{"uri", text(SarifDocumentWriter::fileNameToURI(File))}};
}

json::Object sarifMessage(StringRef Message) {
  return json::Object{{"text", text(Message)}};
}

/// 点 \p P の location。\p Ranges は同じファイルの中の強調する範囲。
json::Object sarifLocation(const SourcePoint &P, ArrayRef<SourceSpan> Ranges) {
  json::Object L{{"physicalLocation",
                  json::Object{{"artifactLocation", sarifArtifact(P.File)},
                               {"region", sarifRegion(P.At, P.At)}}}};
  // annotations の要素は互いに違う（SARIF 2.1.0 の 3.28.6）。
  json::Array Annotations;
  for (const SourceSpan &S : Ranges) {
    json::Value Region = sarifRegion(S.Begin, S.End);
    if (S.File == P.File && !llvm::is_contained(Annotations, Region))
      Annotations.push_back(std::move(Region));
  }
  if (!Annotations.empty())
    L["annotations"] = std::move(Annotations);
  if (P.PresumedLine)
    L["properties"] = json::Object{
        {"presumed", json::Object{{"file", text(P.PresumedFile)},
                                  {"line", P.PresumedLine}}}};
  return L;
}

/// 書き換え \p Edits を一つの fix にする。書き換えはファイルごとにまとめ、
/// ファイルは最初に出た順に並べる。
json::Value sarifFix(ArrayRef<SourceEdit> Edits, StringRef Description) {
  std::vector<StringRef> Files;
  for (const SourceEdit &E : Edits)
    if (!llvm::is_contained(Files, E.Removed.File))
      Files.push_back(E.Removed.File);

  json::Array Changes;
  for (StringRef File : Files) {
    json::Array Replacements;
    for (const SourceEdit &E : Edits) {
      if (E.Removed.File != File)
        continue;
      json::Object R{
          {"deletedRegion", sarifRegion(E.Removed.Begin, E.Removed.End)}};
      if (!E.Inserted.empty())
        R["insertedContent"] = json::Object{{"text", text(E.Inserted)}};
      Replacements.push_back(std::move(R));
    }
    Changes.push_back(json::Object{{"artifactLocation", sarifArtifact(File)},
                                   {"replacements", std::move(Replacements)}});
  }

  json::Object Fix{{"artifactChanges", std::move(Changes)}};
  if (!Description.empty())
    Fix["description"] = sarifMessage(Description);
  return Fix;
}

/// 段の location。種類とモジュールの名前は properties に置く。
json::Object sarifContext(const SourceContext &C) {
  json::Object L = C.Where ? sarifLocation(*C.Where, {}) : json::Object{};
  if (!L.getObject("properties"))
    L["properties"] = json::Object{};
  json::Object &Properties = *L.getObject("properties");
  Properties["kind"] = contextKind(C.How);
  putText(Properties, "module", C.Module);
  return L;
}

/// 診断を SARIF の result にする。段と注記は relatedLocations（段は外側から
/// 内側へ、その後に注記）、直しの案は、その診断か注記の文を説明に持つ fix に
/// なる。
json::Value sarifResult(const StructuredDiagnostic &D) {
  json::Object R{{"level", levelWords(D.Level).Sarif},
                 {"message", sarifMessage(D.Message)}};
  if (D.Level == DiagnosticsEngine::Remark)
    R["kind"] = "informational";
  putText(R, "ruleId", D.Id);
  if (D.Where)
    R["locations"] = json::Array{sarifLocation(*D.Where, D.Ranges)};

  // relatedLocations の id は result の中で互いに違う（3.28.2）。
  json::Array Related;
  auto AddRelated = [&](json::Object L) {
    L["id"] = static_cast<uint64_t>(Related.size());
    Related.push_back(std::move(L));
  };
  for (const SourceContext &C : D.Context)
    AddRelated(sarifContext(C));
  for (const StructuredDiagnostic &Note : D.Notes) {
    json::Object L = Note.Where ? sarifLocation(*Note.Where, Note.Ranges)
                                : json::Object{};
    L["message"] = sarifMessage(Note.Message);
    AddRelated(std::move(L));
  }
  if (!Related.empty())
    R["relatedLocations"] = std::move(Related);

  // fixes の要素は互いに違う（3.27.30）。
  json::Array Fixes;
  auto AddFix = [&](const StructuredDiagnostic &From) {
    if (From.Fixes.empty())
      return;
    json::Value Fix = sarifFix(From.Fixes, From.Message);
    if (!llvm::is_contained(Fixes, Fix))
      Fixes.push_back(std::move(Fix));
  };
  AddFix(D);
  for (const StructuredDiagnostic &Note : D.Notes)
    AddFix(Note);
  if (!Fixes.empty())
    R["fixes"] = std::move(Fixes);

  json::Object Properties;
  putText(Properties, "warning", D.Warning);
  putText(Properties, "category", D.Category);
  if (D.Level == DiagnosticsEngine::Fatal)
    Properties["fatal"] = true;
  if (!Properties.empty())
    R["properties"] = std::move(Properties);
  return R;
}

/// SARIF の run：コンパイラーの一回の起動。Results は results の要素を書く。
void sarifRun(json::OStream &J, Block Results) {
  J.object([&] {
    J.attributeObject("tool", [&] {
      J.attributeObject("driver", [&] {
        J.attribute("name", "clang");
        J.attribute("fullName", getClangFullVersion());
        J.attribute("version", CLANG_VERSION_STRING);
      });
    });
    // 列は Unicode の符号点で数え、ソースは UTF-8 で読む（3.14.27・3.14.24）。
    J.attribute("columnKind", "unicodeCodePoints");
    J.attribute("defaultEncoding", "UTF-8");
    J.attributeArray("results", Results);
  });
}

//===----------------------------------------------------------------------===//
// 文書
//===----------------------------------------------------------------------===//

/// 構造化した診断の形。文書は、Header の欄と、GroupsKey の名前の配列を持つ
/// 一つのオブジェクトで、まとめる時はその配列の要素を並べる。コンパイラーの
/// 一回の起動の項は、Group が配列の一つの要素にまとめる。Group を持たない形
/// では、項がそのまま配列の要素である。
struct Form {
  json::Value (*Item)(const StructuredDiagnostic &);
  ArrayRef<std::pair<llvm::StringLiteral, llvm::StringLiteral>> Header;
  llvm::StringLiteral GroupsKey;
  void (*Group)(json::OStream &J, Block Items);
};

constexpr std::pair<llvm::StringLiteral, llvm::StringLiteral> SarifHeader[] = {
    {"$schema", SarifDocumentWriter::SchemaURI},
    {"version", SarifDocumentWriter::SchemaVersion},
};

constexpr Form SarifForm{sarifResult, SarifHeader, "runs", sarifRun};
constexpr Form JsonForm{jsonDiagnostic, {}, "diagnostics", nullptr};

/// \p F の形。文字の形には無い。
const Form *formOf(Format F) {
  switch (F) {
  case DiagnosticOptions::Clang:
  case DiagnosticOptions::MSVC:
  case DiagnosticOptions::Vi:
    return nullptr;
  case DiagnosticOptions::SARIF:
    return &SarifForm;
  case DiagnosticOptions::JSON:
    return &JsonForm;
  }
  llvm_unreachable("診断の形の値が無い");
}

const Form &structuredForm(Format F) {
  const Form *Shape = formOf(F);
  assert(Shape && "構造化した診断の形でない");
  return *Shape;
}

void writeDocument(json::OStream &J, const Form &Shape, Block Groups) {
  J.object([&] {
    for (const auto &[Key, Content] : Shape.Header)
      J.attribute(Key, Content);
    J.attributeArray(Shape.GroupsKey, Groups);
  });
}

void writeGroup(json::OStream &J, const Form &Shape, Block Items) {
  if (Shape.Group)
    Shape.Group(J, Items);
  else
    Items();
}

/// 部分のファイル \p Path の、まとめる配列の要素。無いファイルは要素を持たない。
llvm::Expected<json::Array> readFragment(const Form &Shape, StringRef Path) {
  llvm::ErrorOr<std::unique_ptr<llvm::MemoryBuffer>> Buffer =
      llvm::MemoryBuffer::getFile(Path, /*IsText=*/false,
                                  /*RequiresNullTerminator=*/false);
  if (!Buffer) {
    if (Buffer.getError() == llvm::errc::no_such_file_or_directory)
      return json::Array();
    return llvm::createFileError(Path, Buffer.getError());
  }

  llvm::Expected<json::Value> Document = json::parse((*Buffer)->getBuffer());
  if (!Document)
    return llvm::createFileError(Path, Document.takeError());
  json::Object *Top = Document->getAsObject();
  json::Array *Groups = Top ? Top->getArray(Shape.GroupsKey) : nullptr;
  if (!Groups)
    return llvm::createFileError(
        Path, llvm::createStringError("文書に配列 '" + Shape.GroupsKey +
                                      "' が無い"));
  return std::move(*Groups);
}

} // namespace

bool nocturne::isStructured(Format F) { return formOf(F) != nullptr; }

bool nocturne::writesStructuredDocument(const DiagnosticOptions &Opts) {
  return Opts.getFormat() == DiagnosticOptions::JSON ||
         (Opts.getFormat() == DiagnosticOptions::SARIF &&
          !Opts.NocturneDiagnosticsFile.empty());
}

StructuredDiagnostic nocturne::describe(DiagnosticsEngine::Level Level,
                                        const Diagnostic &Info) {
  StructuredDiagnostic D;
  D.Level = Level;

  SmallString<256> Message;
  Info.FormatDiagnostic(Message);
  // 強調の切り替えの字は、文字の形の受け手だけが読む印である。
  llvm::erase(Message, ToggleHighlight);
  D.Message = std::string(Message);

  unsigned ID = Info.getID();
  DiagnosticIDs &IDs = *Info.getDiags()->getDiagnosticIDs();
  D.Id = IDs.getStableID(ID);
  // 方言の誤りは警告の制御で変わらないので、警告の名前を持たない。
  if (!Info.getDiags()->isDialectError(ID))
    D.Warning = IDs.getWarningOptionForDiag(ID).str();
  if (unsigned Category = DiagnosticIDs::getCategoryNumberForDiag(ID))
    D.Category = DiagnosticIDs::getCategoryNameFromID(Category).str();
  return D;
}

json::Value nocturne::toItem(Format F, const StructuredDiagnostic &D) {
  return structuredForm(F).Item(D);
}

DocumentFrame nocturne::documentFrame(Format F) {
  const Form &Shape = structuredForm(F);
  std::string Text;
  llvm::raw_string_ostream OS(Text);
  size_t Split = 0;
  {
    json::OStream J(OS);
    writeDocument(J, Shape, [&] {
      writeGroup(J, Shape, [&] { Split = Text.size(); });
    });
  }
  return {Text.substr(0, Split), Text.substr(Split)};
}

void DriverDiagnosticsCollector::HandleDiagnostic(
    DiagnosticsEngine::Level Level, const Diagnostic &Info) {
  DiagnosticConsumer::HandleDiagnostic(Level, Info);
  StructuredDiagnostic D = describe(Level, Info);
  if (Level == DiagnosticsEngine::Note && !Diagnostics.empty())
    Diagnostics.back().Notes.push_back(std::move(D));
  else
    Diagnostics.push_back(std::move(D));
}

llvm::Error nocturne::writeStructuredDiagnostics(
    Format F, ArrayRef<std::string> FragmentPaths,
    const DriverDiagnosticsCollector &Driver, StringRef OutPath) {
  const Form &Shape = structuredForm(F);

  llvm::Error Unread = llvm::Error::success();
  json::Array Groups;
  for (const std::string &Path : FragmentPaths) {
    llvm::Expected<json::Array> Fragment = readFragment(Shape, Path);
    if (!Fragment) {
      Unread = llvm::joinErrors(std::move(Unread), Fragment.takeError());
      continue;
    }
    for (json::Value &Group : *Fragment)
      Groups.push_back(std::move(Group));
  }

  std::string Text;
  llvm::raw_string_ostream OS(Text);
  {
    json::OStream J(OS, /*IndentSize=*/2);
    writeDocument(J, Shape, [&] {
      writeGroup(J, Shape, [&] {
        for (const StructuredDiagnostic &D : Driver.diagnostics())
          J.value(Shape.Item(D));
      });
      for (const json::Value &Group : Groups)
        J.value(Group);
    });
  }
  OS << '\n';

  if (OutPath.empty()) {
    llvm::errs() << Text;
    return Unread;
  }

  llvm::Expected<std::unique_ptr<llvm::FileOutputBuffer>> Out =
      llvm::FileOutputBuffer::create(OutPath, Text.size());
  if (!Out)
    return llvm::joinErrors(std::move(Unread),
                            llvm::createFileError(OutPath, Out.takeError()));
  llvm::copy(Text, (*Out)->getBufferStart());
  if (llvm::Error E = (*Out)->commit())
    return llvm::joinErrors(std::move(Unread),
                            llvm::createFileError(OutPath, std::move(E)));
  return Unread;
}
