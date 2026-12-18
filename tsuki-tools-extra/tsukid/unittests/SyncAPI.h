//===--- SyncAPI.h - Sync version of TsukidServer's API ----------*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file contains synchronous versions of TsukidServer's async API. We
// deliberately don't expose the sync API outside tests to encourage using the
// async versions in tsukid code.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKID_UNITTESTS_SYNCAPI_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKID_UNITTESTS_SYNCAPI_H

#include "TsukidServer.h"
#include "Protocol.h"
#include "index/Index.h"
#include <optional>

namespace tsuki {
namespace tsukid {

// Calls addDocument and then blockUntilIdleForTest.
void runAddDocument(TsukidServer &Server, PathRef File, StringRef Contents,
                    StringRef Version = "null",
                    WantDiagnostics WantDiags = WantDiagnostics::Auto,
                    bool ForceRebuild = false);

llvm::Expected<CodeCompleteResult>
runCodeComplete(TsukidServer &Server, PathRef File, Position Pos,
                tsukid::CodeCompleteOptions Opts);

llvm::Expected<SignatureHelp> runSignatureHelp(TsukidServer &Server,
                                               PathRef File, Position Pos,
                                               MarkupKind DocumentationFormat);

llvm::Expected<std::vector<LocatedSymbol>>
runLocateSymbolAt(TsukidServer &Server, PathRef File, Position Pos);

llvm::Expected<std::vector<DocumentHighlight>>
runFindDocumentHighlights(TsukidServer &Server, PathRef File, Position Pos);

llvm::Expected<RenameResult> runRename(TsukidServer &Server, PathRef File,
                                       Position Pos, StringRef NewName,
                                       const tsukid::RenameOptions &RenameOpts);

llvm::Expected<RenameResult>
runPrepareRename(TsukidServer &Server, PathRef File, Position Pos,
                 std::optional<std::string> NewName,
                 const tsukid::RenameOptions &RenameOpts);

llvm::Expected<tooling::Replacements>
runFormatFile(TsukidServer &Server, PathRef File, const std::vector<Range> &);

SymbolSlab runFuzzyFind(const SymbolIndex &Index, StringRef Query);
SymbolSlab runFuzzyFind(const SymbolIndex &Index, const FuzzyFindRequest &Req);
RefSlab getRefs(const SymbolIndex &Index, SymbolID ID);

llvm::Expected<std::vector<SelectionRange>>
runSemanticRanges(TsukidServer &Server, PathRef File,
                  const std::vector<Position> &Pos);

llvm::Expected<std::optional<tsukid::Path>>
runSwitchHeaderSource(TsukidServer &Server, PathRef File);

llvm::Error runCustomAction(TsukidServer &Server, PathRef File,
                            llvm::function_ref<void(InputsAndAST)>);

} // namespace tsukid
} // namespace tsuki

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKID_UNITTESTS_SYNCAPI_H
