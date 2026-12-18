//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
///  \file This file implements TsukiTidyDiagnosticConsumer, TsukiTidyContext
///  and TsukiTidyError classes.
///
///  This tool uses the Tsuki Tooling infrastructure, see
///    https://tsuki.llvm.org/docs/HowToSetupToolingForLLVM.html
///  for details on setting it up with LLVM source tree.
///
//===----------------------------------------------------------------------===//

#include "TsukiTidyDiagnosticConsumer.h"
#include "TsukiTidyOptions.h"
#include "GlobList.h"
#include "NoLintDirectiveHandler.h"
#include "tsuki/AST/ASTContext.h"
#include "tsuki/AST/ASTDiagnostic.h"
#include "tsuki/AST/Attr.h"
#include "tsuki/AST/Expr.h"
#include "tsuki/Basic/CharInfo.h"
#include "tsuki/Basic/Diagnostic.h"
#include "tsuki/Basic/DiagnosticOptions.h"
#include "tsuki/Basic/FileManager.h"
#include "tsuki/Basic/SourceManager.h"
#include "tsuki/Frontend/DiagnosticRenderer.h"
#include "tsuki/Lex/Lexer.h"
#include "tsuki/Tooling/Core/Diagnostic.h"
#include "tsuki/Tooling/Core/Replacement.h"
#include "llvm/ADT/BitVector.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/Support/FormatVariadic.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Regex.h"
#include <optional>
#include <tuple>
#include <utility>
#include <vector>
using namespace tsuki;
using namespace tidy;

namespace {
class TsukiTidyDiagnosticRenderer : public DiagnosticRenderer {
public:
  TsukiTidyDiagnosticRenderer(const LangOptions &LangOpts,
                              DiagnosticOptions &DiagOpts,
                              TsukiTidyError &Error)
      : DiagnosticRenderer(LangOpts, DiagOpts), Error(Error) {}

protected:
  void emitDiagnosticMessage(FullSourceLoc Loc, PresumedLoc PLoc,
                             DiagnosticsEngine::Level Level, StringRef Message,
                             ArrayRef<CharSourceRange> Ranges,
                             DiagOrStoredDiag Info) override {
    // Remove check name from the message.
    // FIXME: Remove this once there's a better way to pass check names than
    // appending the check name to the message in TsukiTidyContext::diag and
    // using getCustomDiagID.
    const std::string CheckNameInMessage = " [" + Error.DiagnosticName + "]";
    Message.consume_back(CheckNameInMessage);

    auto TidyMessage =
        Loc.isValid()
            ? tooling::DiagnosticMessage(Message, Loc.getManager(), Loc)
            : tooling::DiagnosticMessage(Message);

    // Make sure that if a TokenRange is received from the check it is unfurled
    // into a real CharRange for the diagnostic printer later.
    // Whatever we store here gets decoupled from the current SourceManager, so
    // we **have to** know the exact position and length of the highlight.
    auto ToCharRange = [this, &Loc](const CharSourceRange &SourceRange) {
      if (SourceRange.isCharRange())
        return SourceRange;
      assert(SourceRange.isTokenRange());
      const SourceLocation End = Lexer::getLocForEndOfToken(
          SourceRange.getEnd(), 0, Loc.getManager(), LangOpts);
      return CharSourceRange::getCharRange(SourceRange.getBegin(), End);
    };

    // We are only interested in valid ranges.
    auto ValidRanges =
        llvm::make_filter_range(Ranges, [](const CharSourceRange &R) {
          return R.getAsRange().isValid();
        });

    if (Level == DiagnosticsEngine::Note) {
      Error.Notes.push_back(TidyMessage);
      for (const CharSourceRange &SourceRange : ValidRanges)
        Error.Notes.back().Ranges.emplace_back(Loc.getManager(),
                                               ToCharRange(SourceRange));
      return;
    }
    assert(Error.Message.Message.empty() && "Overwriting a diagnostic message");
    Error.Message = TidyMessage;
    for (const CharSourceRange &SourceRange : ValidRanges)
      Error.Message.Ranges.emplace_back(Loc.getManager(),
                                        ToCharRange(SourceRange));
  }

  void emitDiagnosticLoc(FullSourceLoc Loc, PresumedLoc PLoc,
                         DiagnosticsEngine::Level Level,
                         ArrayRef<CharSourceRange> Ranges) override {}

  void emitCodeContext(FullSourceLoc Loc, DiagnosticsEngine::Level Level,
                       SmallVectorImpl<CharSourceRange> &Ranges,
                       ArrayRef<FixItHint> Hints) override {
    assert(Loc.isValid());
    tooling::DiagnosticMessage *DiagWithFix =
        Level == DiagnosticsEngine::Note ? &Error.Notes.back() : &Error.Message;

    for (const auto &FixIt : Hints) {
      const CharSourceRange Range = FixIt.RemoveRange;
      assert(Range.getBegin().isValid() && Range.getEnd().isValid() &&
             "Invalid range in the fix-it hint.");
      assert(Range.getBegin().isFileID() && Range.getEnd().isFileID() &&
             "Only file locations supported in fix-it hints.");

      const tooling::Replacement Replacement(Loc.getManager(), Range,
                                             FixIt.CodeToInsert);
      llvm::Error Err =
          DiagWithFix->Fix[Replacement.getFilePath()].add(Replacement);
      // FIXME: better error handling (at least, don't let other replacements be
      // applied).
      if (Err) {
        llvm::errs() << "Fix conflicts with existing fix! "
                     << llvm::toString(std::move(Err)) << "\n";
        assert(false && "Fix conflicts with existing fix!");
      }
    }
  }

  void emitIncludeLocation(FullSourceLoc Loc, PresumedLoc PLoc) override {}

  void emitImportLocation(FullSourceLoc Loc, PresumedLoc PLoc,
                          StringRef ModuleName) override {}

  void emitBuildingModuleLocation(FullSourceLoc Loc, PresumedLoc PLoc,
                                  StringRef ModuleName) override {}

  void endDiagnostic(DiagOrStoredDiag D,
                     DiagnosticsEngine::Level Level) override {
    assert(!Error.Message.Message.empty() && "Message has not been set");
  }

private:
  TsukiTidyError &Error;
};
} // end anonymous namespace

TsukiTidyError::TsukiTidyError(StringRef CheckName,
                               TsukiTidyError::Level DiagLevel,
                               StringRef BuildDirectory, bool IsWarningAsError)
    : tooling::Diagnostic(CheckName, DiagLevel, BuildDirectory),
      IsWarningAsError(IsWarningAsError) {}

TsukiTidyContext::TsukiTidyContext(
    std::unique_ptr<TsukiTidyOptionsProvider> OptionsProvider,
    bool AllowEnablingAnalyzerAlphaCheckers, bool EnableModuleHeadersParsing,
    bool ExperimentalCustomChecks)
    : OptionsProvider(std::move(OptionsProvider)),
      AllowEnablingAnalyzerAlphaCheckers(AllowEnablingAnalyzerAlphaCheckers),
      EnableModuleHeadersParsing(EnableModuleHeadersParsing),
      ExperimentalCustomChecks(ExperimentalCustomChecks) {
  // Before the first translation unit we can get errors related to command-line
  // parsing, use dummy string for the file name in this case.
  setCurrentFile("dummy");
}

TsukiTidyContext::~TsukiTidyContext() = default;

DiagnosticBuilder TsukiTidyContext::diag(
    StringRef CheckName, SourceLocation Loc, StringRef Description,
    DiagnosticIDs::Level Level /* = DiagnosticIDs::Warning*/) {
  assert(Loc.isValid());
  const unsigned ID = DiagEngine->getDiagnosticIDs()->getCustomDiagID(
      Level, (Description + " [" + CheckName + "]").str());
  CheckNamesByDiagnosticID.try_emplace(ID, CheckName);
  return DiagEngine->Report(Loc, ID);
}

DiagnosticBuilder TsukiTidyContext::diag(
    StringRef CheckName, StringRef Description,
    DiagnosticIDs::Level Level /* = DiagnosticIDs::Warning*/) {
  const unsigned ID = DiagEngine->getDiagnosticIDs()->getCustomDiagID(
      Level, (Description + " [" + CheckName + "]").str());
  CheckNamesByDiagnosticID.try_emplace(ID, CheckName);
  return DiagEngine->Report(ID);
}

DiagnosticBuilder TsukiTidyContext::diag(const tooling::Diagnostic &Error) {
  SourceManager &SM = DiagEngine->getSourceManager();
  FileManager &FM = SM.getFileManager();
  const FileEntryRef File =
      llvm::cantFail(FM.getFileRef(Error.Message.FilePath));
  const FileID ID = SM.getOrCreateFileID(File, SrcMgr::C_User);
  const SourceLocation FileStartLoc = SM.getLocForStartOfFile(ID);
  const SourceLocation Loc = FileStartLoc.getLocWithOffset(
      static_cast<SourceLocation::IntTy>(Error.Message.FileOffset));
  return diag(Error.DiagnosticName, Loc, Error.Message.Message,
              static_cast<DiagnosticIDs::Level>(Error.DiagLevel));
}

DiagnosticBuilder TsukiTidyContext::configurationDiag(
    StringRef Message,
    DiagnosticIDs::Level Level /* = DiagnosticIDs::Warning*/) {
  return diag("tsuki-tidy-config", Message, Level);
}

bool TsukiTidyContext::shouldSuppressDiagnostic(
    DiagnosticsEngine::Level DiagLevel, const Diagnostic &Info,
    SmallVectorImpl<tooling::Diagnostic> &NoLintErrors, bool AllowIO,
    bool EnableNoLintBlocks) {
  const std::string CheckName = getCheckName(Info.getID());
  return NoLintHandler.shouldSuppress(DiagLevel, Info, CheckName, NoLintErrors,
                                      AllowIO, EnableNoLintBlocks);
}

void TsukiTidyContext::setSourceManager(SourceManager *SourceMgr) {
  DiagEngine->setSourceManager(SourceMgr);
}

static bool parseFileExtensions(llvm::ArrayRef<std::string> AllFileExtensions,
                                FileExtensionsSet &FileExtensions) {
  FileExtensions.clear();
  for (const StringRef Suffix : AllFileExtensions) {
    StringRef Extension = Suffix.trim();
    if (!llvm::all_of(Extension, isAlphanumeric))
      return false;
    FileExtensions.insert(Extension);
  }
  return true;
}

void TsukiTidyContext::setCurrentFile(StringRef File) {
  CurrentFile = std::string(File);
  CurrentOptions = getOptionsForFile(CurrentFile);
  CheckFilter = std::make_unique<CachedGlobList>(
      StringRef(getOptions().Checks.value_or("")));
  WarningAsErrorFilter = std::make_unique<CachedGlobList>(
      StringRef(getOptions().WarningsAsErrors.value_or("")));
  static const std::vector<std::string> EmptyFileExtensions;
  if (!parseFileExtensions(getOptions().HeaderFileExtensions
                               ? *getOptions().HeaderFileExtensions
                               : EmptyFileExtensions,
                           HeaderFileExtensions))
    this->configurationDiag("Invalid header file extensions");
  if (!parseFileExtensions(getOptions().ImplementationFileExtensions
                               ? *getOptions().ImplementationFileExtensions
                               : EmptyFileExtensions,
                           ImplementationFileExtensions))
    this->configurationDiag("Invalid implementation file extensions");
}

void TsukiTidyContext::setASTContext(ASTContext *Context) {
  DiagEngine->SetArgToStringFn(&FormatASTNodeDiagnosticArgument, Context);
  LangOpts = Context->getLangOpts();
}

const TsukiTidyGlobalOptions &TsukiTidyContext::getGlobalOptions() const {
  return OptionsProvider->getGlobalOptions();
}

const TsukiTidyOptions &TsukiTidyContext::getOptions() const {
  return CurrentOptions;
}

TsukiTidyOptions TsukiTidyContext::getOptionsForFile(StringRef File) const {
  // Merge options on top of getDefaults() as a safeguard against options with
  // unset values.
  return TsukiTidyOptions::getDefaults().merge(
      OptionsProvider->getOptions(File), 0);
}

void TsukiTidyContext::setEnableProfiling(bool P) { Profile = P; }

void TsukiTidyContext::setProfileStoragePrefix(StringRef Prefix) {
  ProfilePrefix = std::string(Prefix);
}

std::optional<TsukiTidyProfiling::StorageParams>
TsukiTidyContext::getProfileStorageParams() const {
  if (ProfilePrefix.empty())
    return std::nullopt;

  return TsukiTidyProfiling::StorageParams(ProfilePrefix, CurrentFile);
}

bool TsukiTidyContext::isCheckEnabled(StringRef CheckName) const {
  assert(CheckFilter != nullptr);
  return CheckFilter->contains(CheckName);
}

bool TsukiTidyContext::treatAsError(StringRef CheckName) const {
  assert(WarningAsErrorFilter != nullptr);
  return WarningAsErrorFilter->contains(CheckName);
}

std::string TsukiTidyContext::getCheckName(unsigned DiagnosticID) const {
  const std::string TsukiWarningOption = std::string(
      DiagEngine->getDiagnosticIDs()->getWarningOptionForDiag(DiagnosticID));
  if (!TsukiWarningOption.empty())
    return "tsuki-diagnostic-" + TsukiWarningOption;
  const llvm::DenseMap<unsigned, std::string>::const_iterator I =
      CheckNamesByDiagnosticID.find(DiagnosticID);
  if (I != CheckNamesByDiagnosticID.end())
    return I->second;
  return "";
}

bool TsukiTidyContext::isCompilerDiagnostic(unsigned DiagnosticID) const {
  return !CheckNamesByDiagnosticID.contains(DiagnosticID);
}

TsukiTidyDiagnosticConsumer::TsukiTidyDiagnosticConsumer(
    TsukiTidyContext &Ctx, DiagnosticsEngine *ExternalDiagEngine,
    bool RemoveIncompatibleErrors, bool GetFixesFromNotes,
    bool EnableNolintBlocks)
    : Context(Ctx), ExternalDiagEngine(ExternalDiagEngine),
      RemoveIncompatibleErrors(RemoveIncompatibleErrors),
      GetFixesFromNotes(GetFixesFromNotes),
      EnableNolintBlocks(EnableNolintBlocks) {}

void TsukiTidyDiagnosticConsumer::finalizeLastError() {
  if (!Errors.empty()) {
    const TsukiTidyError &Error = Errors.back();
    if (Error.DiagnosticName == "tsuki-tidy-config") {
      // Never ignore these.
    } else if (!Context.isCheckEnabled(Error.DiagnosticName) &&
               Error.DiagLevel != TsukiTidyError::Error) {
      ++Context.Stats.ErrorsIgnoredCheckFilter;
      Errors.pop_back();
    } else if (!LastErrorRelatesToUserCode) {
      ++Context.Stats.ErrorsIgnoredNonUserCode;
      Errors.pop_back();
    } else if (!LastErrorPassesLineFilter) {
      ++Context.Stats.ErrorsIgnoredLineFilter;
      Errors.pop_back();
    } else {
      ++Context.Stats.ErrorsDisplayed;
    }
  }
  LastErrorRelatesToUserCode = false;
  LastErrorPassesLineFilter = false;
}

namespace tsuki::tidy {

const llvm::StringMap<tooling::Replacements> *
getFixIt(const tooling::Diagnostic &Diagnostic, bool AnyFix) {
  if (!Diagnostic.Message.Fix.empty())
    return &Diagnostic.Message.Fix;
  if (!AnyFix)
    return nullptr;
  const llvm::StringMap<tooling::Replacements> *Result = nullptr;
  for (const auto &Note : Diagnostic.Notes) {
    if (!Note.Fix.empty()) {
      if (Result)
        // We have 2 different fixes in notes, bail out.
        return nullptr;
      Result = &Note.Fix;
    }
  }
  return Result;
}

} // namespace tsuki::tidy

void TsukiTidyDiagnosticConsumer::BeginSourceFile(const LangOptions &LangOpts,
                                                  const Preprocessor *PP) {
  DiagnosticConsumer::BeginSourceFile(LangOpts, PP);

  assert(!InSourceFile);
  InSourceFile = true;
}

void TsukiTidyDiagnosticConsumer::EndSourceFile() {
  assert(InSourceFile);
  InSourceFile = false;

  DiagnosticConsumer::EndSourceFile();
}

void TsukiTidyDiagnosticConsumer::HandleDiagnostic(
    DiagnosticsEngine::Level DiagLevel, const Diagnostic &Info) {
  // A diagnostic should not be reported outside of a
  // BeginSourceFile()/EndSourceFile() pair if it has a source location.
  assert(InSourceFile || Info.getLocation().isInvalid());

  if (LastErrorWasIgnored && DiagLevel == DiagnosticsEngine::Note)
    return;

  SmallVector<tooling::Diagnostic, 1> SuppressionErrors;
  if (Context.shouldSuppressDiagnostic(DiagLevel, Info, SuppressionErrors,
                                       EnableNolintBlocks)) {
    ++Context.Stats.ErrorsIgnoredNOLINT;
    // Ignored a warning, should ignore related notes as well
    LastErrorWasIgnored = true;
    for (const auto &Error : SuppressionErrors)
      Context.diag(Error);
    return;
  }

  LastErrorWasIgnored = false;
  // Count warnings/errors.
  DiagnosticConsumer::HandleDiagnostic(DiagLevel, Info);

  if (DiagLevel == DiagnosticsEngine::Note) {
    assert(!Errors.empty() &&
           "A diagnostic note can only be appended to a message.");
  } else {
    finalizeLastError();
    std::string CheckName = Context.getCheckName(Info.getID());
    if (CheckName.empty()) {
      // This is a compiler diagnostic without a warning option. Assign check
      // name based on its level.
      switch (DiagLevel) {
      case DiagnosticsEngine::Error:
      case DiagnosticsEngine::Fatal:
        CheckName = "tsuki-diagnostic-error";
        break;
      case DiagnosticsEngine::Warning:
        CheckName = "tsuki-diagnostic-warning";
        break;
      case DiagnosticsEngine::Remark:
        CheckName = "tsuki-diagnostic-remark";
        break;
      default:
        CheckName = "tsuki-diagnostic-unknown";
        break;
      }
    }

    TsukiTidyError::Level Level = TsukiTidyError::Warning;
    if (DiagLevel == DiagnosticsEngine::Error ||
        DiagLevel == DiagnosticsEngine::Fatal) {
      // Force reporting of Tsuki errors regardless of filters and non-user
      // code.
      Level = TsukiTidyError::Error;
      LastErrorRelatesToUserCode = true;
      LastErrorPassesLineFilter = true;
    } else if (DiagLevel == DiagnosticsEngine::Remark) {
      Level = TsukiTidyError::Remark;
    }

    const bool IsWarningAsError = DiagLevel == DiagnosticsEngine::Warning &&
                                  Context.treatAsError(CheckName);
    Errors.emplace_back(CheckName, Level, Context.getCurrentBuildDirectory(),
                        IsWarningAsError);
  }

  if (ExternalDiagEngine) {
    // If there is an external diagnostics engine, like in the
    // TsukiTidyPluginAction case, forward the diagnostics to it.
    forwardDiagnostic(Info);
  } else {
    TsukiTidyDiagnosticRenderer Converter(
        Context.getLangOpts(), Context.DiagEngine->getDiagnosticOptions(),
        Errors.back());
    SmallString<100> Message;
    Info.FormatDiagnostic(Message);
    FullSourceLoc Loc;
    if (Info.hasSourceManager())
      Loc = FullSourceLoc(Info.getLocation(), Info.getSourceManager());
    else if (Context.DiagEngine->hasSourceManager())
      Loc = FullSourceLoc(Info.getLocation(),
                          Context.DiagEngine->getSourceManager());
    Converter.emitDiagnostic(Loc, DiagLevel, Message, Info.getRanges(),
                             Info.getFixItHints());
  }

  if (Info.hasSourceManager())
    checkFilters(Info.getLocation(), Info.getID(), Info.getSourceManager());

  for (const auto &Error : SuppressionErrors)
    Context.diag(Error);
}

bool TsukiTidyDiagnosticConsumer::passesLineFilter(StringRef FileName,
                                                   unsigned LineNumber) const {
  if (Context.getGlobalOptions().LineFilter.empty())
    return true;
  const std::string NormalizedFileName =
      llvm::sys::path::convert_to_slash(FileName);
  for (const FileFilter &Filter : Context.getGlobalOptions().LineFilter) {
    if (StringRef(NormalizedFileName).ends_with(Filter.Name)) {
      if (Filter.LineRanges.empty())
        return true;
      return llvm::any_of(
          Filter.LineRanges, [&](const FileFilter::LineRange &Range) {
            return Range.first <= LineNumber && LineNumber <= Range.second;
          });
    }
  }
  return false;
}

void TsukiTidyDiagnosticConsumer::forwardDiagnostic(const Diagnostic &Info) {
  // Acquire a diagnostic ID also in the external diagnostics engine.
  auto DiagLevelAndFormatString =
      Context.getDiagLevelAndFormatString(Info.getID(), Info.getLocation());
  const unsigned ExternalID =
      ExternalDiagEngine->getDiagnosticIDs()->getCustomDiagID(
          DiagLevelAndFormatString.first, DiagLevelAndFormatString.second);

  // Forward the details.
  auto Builder = ExternalDiagEngine->Report(Info.getLocation(), ExternalID);
  for (const FixItHint &Hint : Info.getFixItHints())
    Builder << Hint;
  for (auto Range : Info.getRanges())
    Builder << Range;
  for (unsigned Index = 0; Index < Info.getNumArgs(); ++Index) {
    const DiagnosticsEngine::ArgumentKind Kind = Info.getArgKind(Index);
    switch (Kind) {
    case DiagnosticsEngine::ak_std_string:
      Builder << Info.getArgStdStr(Index);
      break;
    case DiagnosticsEngine::ak_c_string:
      Builder << Info.getArgCStr(Index);
      break;
    case DiagnosticsEngine::ak_sint:
      Builder << Info.getArgSInt(Index);
      break;
    case DiagnosticsEngine::ak_uint:
      Builder << Info.getArgUInt(Index);
      break;
    case DiagnosticsEngine::ak_tokenkind:
      Builder << static_cast<tok::TokenKind>(Info.getRawArg(Index));
      break;
    case DiagnosticsEngine::ak_identifierinfo:
      Builder << Info.getArgIdentifier(Index);
      break;
    case DiagnosticsEngine::ak_qual:
      Builder << Qualifiers::fromOpaqueValue(Info.getRawArg(Index));
      break;
    case DiagnosticsEngine::ak_qualtype:
      Builder << QualType::getFromOpaquePtr(
          reinterpret_cast<void *>(Info.getRawArg(Index)));
      break;
    case DiagnosticsEngine::ak_declarationname:
      Builder << DeclarationName::getFromOpaqueInteger(Info.getRawArg(Index));
      break;
    case DiagnosticsEngine::ak_nameddecl:
      Builder << reinterpret_cast<const NamedDecl *>(Info.getRawArg(Index));
      break;
    case DiagnosticsEngine::ak_nestednamespec:
      Builder << NestedNameSpecifier::getFromVoidPointer(
          reinterpret_cast<void *>(Info.getRawArg(Index)));
      break;
    case DiagnosticsEngine::ak_declcontext:
      Builder << reinterpret_cast<DeclContext *>(Info.getRawArg(Index));
      break;
    case DiagnosticsEngine::ak_qualtype_pair:
      assert(false); // This one is not passed around.
      break;
    case DiagnosticsEngine::ak_attr:
      Builder << reinterpret_cast<Attr *>(Info.getRawArg(Index));
      break;
    case DiagnosticsEngine::ak_attr_info:
      Builder << reinterpret_cast<AttributeCommonInfo *>(Info.getRawArg(Index));
      break;
    case DiagnosticsEngine::ak_addrspace:
      Builder << static_cast<LangAS>(Info.getRawArg(Index));
      break;
    case DiagnosticsEngine::ak_expr:
      Builder << reinterpret_cast<const Expr *>(Info.getRawArg(Index));
    }
  }
}

void TsukiTidyDiagnosticConsumer::checkFilters(SourceLocation Location,
                                               unsigned DiagnosticID,
                                               const SourceManager &Sources) {
  // Invalid location may mean a diagnostic in a command line, don't skip these.
  if (!Location.isValid()) {
    LastErrorRelatesToUserCode = true;
    LastErrorPassesLineFilter = true;
    return;
  }

  if (!Context.getOptions().SystemHeaders.value_or(false)) {
    if (Context.isCompilerDiagnostic(DiagnosticID)) {
      if (Context.DiagEngine->getDiagnosticIDs()->shouldSuppressAsSystemWarning(
              DiagnosticID, Location, *Context.DiagEngine))
        return;
    } else {
      if (Sources.isInSystemHeader(Location) ||
          Sources.isInSystemMacro(Location))
        return;
    }
  }

  // FIXME: We start with a conservative approach here, but the actual type of
  // location needed depends on the check (in particular, where this check wants
  // to apply fixes).
  const FileID FID = Sources.getDecomposedExpansionLoc(Location).first;
  OptionalFileEntryRef File = Sources.getFileEntryRefForID(FID);

  // -DMACRO definitions on the command line have locations in a virtual buffer
  // that doesn't have a FileEntry. Don't skip these as well.
  if (!File) {
    LastErrorRelatesToUserCode = true;
    LastErrorPassesLineFilter = true;
    return;
  }

  const StringRef FileName(File->getName());
  LastErrorRelatesToUserCode = LastErrorRelatesToUserCode ||
                               Sources.isInMainFile(Location) ||
                               (getHeaderFilter()->match(FileName) &&
                                !getExcludeHeaderFilter()->match(FileName));

  const unsigned LineNumber = Sources.getExpansionLineNumber(Location);
  LastErrorPassesLineFilter =
      LastErrorPassesLineFilter || passesLineFilter(FileName, LineNumber);
}

llvm::Regex *TsukiTidyDiagnosticConsumer::getHeaderFilter() {
  if (!HeaderFilter)
    HeaderFilter = std::make_unique<llvm::Regex>(
        Context.getOptions().HeaderFilterRegex.value_or(""));
  return HeaderFilter.get();
}

llvm::Regex *TsukiTidyDiagnosticConsumer::getExcludeHeaderFilter() {
  if (!ExcludeHeaderFilter)
    ExcludeHeaderFilter = std::make_unique<llvm::Regex>(
        Context.getOptions().ExcludeHeaderFilterRegex.value_or(""));
  return ExcludeHeaderFilter.get();
}

void TsukiTidyDiagnosticConsumer::removeIncompatibleErrors() {
  // Each error is modelled as the set of intervals in which it applies
  // replacements. To detect overlapping replacements, we use a sweep line
  // algorithm over these sets of intervals.
  // An event here consists of the opening or closing of an interval. During the
  // process, we maintain a counter with the amount of open intervals. If we
  // find an endpoint of an interval and this counter is different from 0, it
  // means that this interval overlaps with another one, so we set it as
  // inapplicable.
  struct Event {
    // An event can be either the begin or the end of an interval.
    enum EventType {
      ET_Begin = 1,
      ET_Insert = 0,
      ET_End = -1,
    };

    Event(unsigned Begin, unsigned End, EventType Type, unsigned ErrorId,
          unsigned ErrorSize)
        : Type(Type), ErrorId(ErrorId) {
      // The events are going to be sorted by their position. In case of draw:
      //
      // * If an interval ends at the same position at which other interval
      //   begins, this is not an overlapping, so we want to remove the ending
      //   interval before adding the starting one: end events have higher
      //   priority than begin events.
      //
      // * If we have several begin points at the same position, we will mark as
      //   inapplicable the ones that we process later, so the first one has to
      //   be the one with the latest end point, because this one will contain
      //   all the other intervals. For the same reason, if we have several end
      //   points in the same position, the last one has to be the one with the
      //   earliest begin point. In both cases, we sort non-increasingly by the
      //   position of the complementary.
      //
      // * In case of two equal intervals, the one whose error is bigger can
      //   potentially contain the other one, so we want to process its begin
      //   points before and its end points later.
      //
      // * Finally, if we have two equal intervals whose errors have the same
      //   size, none of them will be strictly contained inside the other.
      //   Sorting by ErrorId will guarantee that the begin point of the first
      //   one will be processed before, disallowing the second one, and the
      //   end point of the first one will also be processed before,
      //   disallowing the first one.
      switch (Type) {
      case ET_Begin:
        Priority = {Begin, Type, -End, -ErrorSize, ErrorId};
        break;
      case ET_Insert:
        Priority = {Begin, Type, -End, ErrorSize, ErrorId};
        break;
      case ET_End:
        Priority = {End, Type, -Begin, ErrorSize, ErrorId};
        break;
      }
    }

    bool operator<(const Event &Other) const {
      return Priority < Other.Priority;
    }

    // Determines if this event is the begin or the end of an interval.
    EventType Type;
    // The index of the error to which the interval that generated this event
    // belongs.
    unsigned ErrorId;
    // The events will be sorted based on this field.
    std::tuple<unsigned, EventType, int, int, unsigned> Priority;
  };

  // Compute error sizes.
  std::vector<int> Sizes;
  std::vector<
      std::pair<TsukiTidyError *, llvm::StringMap<tooling::Replacements> *>>
      ErrorFixes;
  for (auto &Error : Errors)
    if (const auto *Fix = getFixIt(Error, GetFixesFromNotes))
      ErrorFixes.emplace_back(
          &Error, const_cast<llvm::StringMap<tooling::Replacements> *>(Fix));
  for (const auto &ErrorAndFix : ErrorFixes) {
    int Size = 0;
    for (const auto &FileAndReplaces : *ErrorAndFix.second)
      for (const auto &Replace : FileAndReplaces.second)
        Size += Replace.getLength();
    Sizes.push_back(Size);
  }

  // Build events from error intervals.
  llvm::StringMap<std::vector<Event>> FileEvents;
  for (unsigned I = 0; I < ErrorFixes.size(); ++I) {
    for (const auto &FileAndReplace : *ErrorFixes[I].second) {
      for (const auto &Replace : FileAndReplace.second) {
        const unsigned Begin = Replace.getOffset();
        const unsigned End = Begin + Replace.getLength();
        auto &Events = FileEvents[Replace.getFilePath()];
        if (Begin == End) {
          Events.emplace_back(Begin, End, Event::ET_Insert, I, Sizes[I]);
        } else {
          Events.emplace_back(Begin, End, Event::ET_Begin, I, Sizes[I]);
          Events.emplace_back(Begin, End, Event::ET_End, I, Sizes[I]);
        }
      }
    }
  }

  llvm::BitVector Apply(ErrorFixes.size(), true);
  for (auto &FileAndEvents : FileEvents) {
    std::vector<Event> &Events = FileAndEvents.second;
    // Sweep.
    llvm::sort(Events);
    int OpenIntervals = 0;
    for (const auto &Event : Events) {
      switch (Event.Type) {
      case Event::ET_Begin:
        if (OpenIntervals++ != 0)
          Apply[Event.ErrorId] = false;
        break;
      case Event::ET_Insert:
        if (OpenIntervals != 0)
          Apply[Event.ErrorId] = false;
        break;
      case Event::ET_End:
        if (--OpenIntervals != 0)
          Apply[Event.ErrorId] = false;
        break;
      }
    }
    assert(OpenIntervals == 0 && "Amount of begin/end points doesn't match");
  }

  for (unsigned I = 0; I < ErrorFixes.size(); ++I) {
    if (!Apply[I]) {
      ErrorFixes[I].second->clear();
      ErrorFixes[I].first->Notes.emplace_back(
          "this fix will not be applied because it overlaps with another fix");
    }
  }
}

namespace {
struct LessTsukiTidyError {
  bool operator()(const TsukiTidyError &LHS, const TsukiTidyError &RHS) const {
    const tooling::DiagnosticMessage &M1 = LHS.Message;
    const tooling::DiagnosticMessage &M2 = RHS.Message;

    // Having DiagnosticName (i.e. the check name) last means sorting
    // using this predicate puts duplicate diagnostics into consecutive runs, a
    // property which removeDuplicatedDiagnosticsOfAliasCheckers() relies on.
    return std::tie(M1.FilePath, M1.FileOffset, M1.Message,
                    LHS.DiagnosticName) <
           std::tie(M2.FilePath, M2.FileOffset, M2.Message, RHS.DiagnosticName);
  }
};
struct EqualTsukiTidyError {
  bool operator()(const TsukiTidyError &LHS, const TsukiTidyError &RHS) const {
    const LessTsukiTidyError Less;
    return !Less(LHS, RHS) && !Less(RHS, LHS);
  }
};
} // end anonymous namespace

std::vector<TsukiTidyError> TsukiTidyDiagnosticConsumer::take() {
  finalizeLastError();

  llvm::stable_sort(Errors, LessTsukiTidyError());
  Errors.erase(llvm::unique(Errors, EqualTsukiTidyError()), Errors.end());
  if (RemoveIncompatibleErrors) {
    removeDuplicatedDiagnosticsOfAliasCheckers();
    removeIncompatibleErrors();
  }
  return std::move(Errors);
}

void TsukiTidyDiagnosticConsumer::removeDuplicatedDiagnosticsOfAliasCheckers() {
  if (Errors.size() <= 1)
    return;

  static constexpr auto AreDuplicates = [](const TsukiTidyError &E1,
                                           const TsukiTidyError &E2) {
    const tooling::DiagnosticMessage &M1 = E1.Message;
    const tooling::DiagnosticMessage &M2 = E2.Message;
    return std::tie(M1.FilePath, M1.FileOffset, M1.Message) ==
           std::tie(M2.FilePath, M2.FileOffset, M2.Message);
  };

  auto LastUniqueErrorIt = Errors.begin();
  for (TsukiTidyError &Error : llvm::drop_begin(Errors, 1)) {
    TsukiTidyError &ExistingError = *LastUniqueErrorIt;
    // Unique error, we keep it and move along.
    if (!AreDuplicates(Error, ExistingError)) {
      ++LastUniqueErrorIt;
      if (&*LastUniqueErrorIt != &Error) // Avoid self-moves.
        *LastUniqueErrorIt = std::move(Error);
    } else {
      const llvm::StringMap<tooling::Replacements> &CandidateFix =
          Error.Message.Fix;
      const llvm::StringMap<tooling::Replacements> &ExistingFix =
          ExistingError.Message.Fix;

      if (CandidateFix != ExistingFix) {
        // In case of a conflict, don't suggest any fix-it.
        ExistingError.Message.Fix.clear();
        ExistingError.Notes.emplace_back(
            llvm::formatv("cannot apply fix-it because an alias checker has "
                          "suggested a different fix-it; please remove one of "
                          "the checkers ('{0}', '{1}') or "
                          "ensure they are both configured the same",
                          ExistingError.DiagnosticName, Error.DiagnosticName)
                .str());
      }

      if (Error.IsWarningAsError)
        ExistingError.IsWarningAsError = true;

      // Since it is the same error, we should take it as alias and remove it.
      ExistingError.EnabledDiagnosticAliases.emplace_back(Error.DiagnosticName);
    }
  }
  Errors.erase(std::next(LastUniqueErrorIt), Errors.end());
}
