//===--- NocturneDependencyCollector.cpp - 翻訳単位の NDEP の部分 ----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/Basic/DiagnosticFrontend.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Frontend/ASTUnit.h"
#include "clang/Frontend/Utils.h"
#include "clang/Lex/HeaderSearch.h"
#include "clang/Lex/ModuleMap.h"
#include "clang/Lex/PPCallbacks.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Serialization/ASTReader.h"
#include "clang/Serialization/ModuleManager.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/IOSandbox.h"

using namespace clang;
using nocturne::DependencyKind;

namespace {

bool isModuleKind(serialization::ModuleKind Kind) {
  return Kind == serialization::MK_ImplicitModule ||
         Kind == serialization::MK_ExplicitModule ||
         Kind == serialization::MK_PrebuiltModule;
}

class NocturnePPCallbacks final : public PPCallbacks {
  NocturneDependencyCollector &Deps;
  const SourceManager &SM;

public:
  NocturnePPCallbacks(NocturneDependencyCollector &Deps,
                      const SourceManager &SM)
      : Deps(Deps), SM(SM) {}

  void LexedFileChanged(FileID FID, LexedFileChangeReason Reason,
                        SrcMgr::CharacteristicKind FileType, FileID PrevFID,
                        SourceLocation Loc) override {
    // 主のファイルは入力で、ドライバーが IN に加える。
    if (Reason != LexedFileChangeReason::EnterFile ||
        FID == SM.getMainFileID())
      return;
    if (OptionalFileEntryRef File = SM.getFileEntryRefForID(FID))
      Deps.noteFile(File->getName(), SrcMgr::isSystem(FileType));
  }

  void FileSkipped(const FileEntryRef &SkippedFile, const Token &FilenameTok,
                   SrcMgr::CharacteristicKind FileType) override {
    Deps.noteFile(SkippedFile.getName(), SrcMgr::isSystem(FileType));
  }

  void HasInclude(SourceLocation Loc, StringRef FileName, bool IsAngled,
                  OptionalFileEntryRef File,
                  SrcMgr::CharacteristicKind FileType) override {
    if (File)
      Deps.noteFile(File->getName(), SrcMgr::isSystem(FileType));
  }

  // \#embed の資源は見出しでないので、システムの見出しのフォルダーの物にしない。
  void EmbedDirective(SourceLocation HashLoc, StringRef FileName,
                      bool IsAngled, OptionalFileEntryRef File,
                      const LexEmbedParametersResult &Params) override {
    if (File)
      Deps.noteFile(File->getName(), /*IsSystem=*/false);
  }

  void HasEmbed(SourceLocation Loc, StringRef FileName, bool IsAngled,
                OptionalFileEntryRef File) override {
    if (File)
      Deps.noteFile(File->getName(), /*IsSystem=*/false);
  }
};

class NocturneModuleMapCallbacks final : public ModuleMapCallbacks {
  NocturneDependencyCollector &Deps;

public:
  explicit NocturneModuleMapCallbacks(NocturneDependencyCollector &Deps)
      : Deps(Deps) {}

  void moduleMapFileRead(SourceLocation FileStart, FileEntryRef File,
                         bool IsSystem) override {
    Deps.noteFile(File.getName(), IsSystem);
  }
};

class NocturneHeaderSearchCallbacks final : public HeaderSearchCallbacks {
  NocturneDependencyCollector &Deps;

public:
  explicit NocturneHeaderSearchCallbacks(NocturneDependencyCollector &Deps)
      : Deps(Deps) {}

  void candidateMissing(StringRef Path, bool IsSystem) override {
    Deps.noteMissing(Path, IsSystem);
  }
};

class NocturneASTReaderListener final : public ASTReaderListener {
  NocturneDependencyCollector &Deps;

public:
  explicit NocturneASTReaderListener(NocturneDependencyCollector &Deps)
      : Deps(Deps) {}

  void visitModuleFile(ModuleFileName Filename, serialization::ModuleKind Kind,
                       bool DirectlyImported) override {
    if (isModuleKind(Kind) && !Filename.isInMemory())
      Deps.noteModuleFile(Filename, DirectlyImported);
  }
};

} // namespace

NocturneDependencyCollector::NocturneDependencyCollector(
    const DependencyOutputOptions &Opts)
    : File(Opts.NocturneDepsFile), System(Opts.NocturneDepsSystem),
      Misses(Opts.NocturneDepsMisses), Modules(Opts.NocturneDepsModules) {}

void NocturneDependencyCollector::attachToPreprocessor(Preprocessor &PP) {
  PP.addPPCallbacks(
      std::make_unique<NocturnePPCallbacks>(*this, PP.getSourceManager()));
  HeaderSearch &HS = PP.getHeaderSearchInfo();
  HS.getModuleMap().addModuleMapCallbacks(
      std::make_unique<NocturneModuleMapCallbacks>(*this));
  if (!Misses)
    return;
  // 探す先のフォルダーは、前処理器を作る時に照らし終えている。
  for (const auto &[Dir, IsSystem] : HS.getMissingSearchDirs())
    noteMissing(Dir, IsSystem);
  HS.addHeaderSearchCallbacks(
      std::make_unique<NocturneHeaderSearchCallbacks>(*this));
}

void NocturneDependencyCollector::attachToASTReader(ASTReader &R) {
  R.addListener(std::make_unique<NocturneASTReaderListener>(*this));
}

void NocturneDependencyCollector::noteFile(StringRef Path, bool IsSystem) {
  if (System || !IsSystem)
    Report.add(DependencyKind::Dep, Path);
}

void NocturneDependencyCollector::noteMissing(StringRef Path, bool IsSystem) {
  if (Misses && (System || !IsSystem))
    Report.add(DependencyKind::Miss, Path);
}

void NocturneDependencyCollector::noteModuleFile(StringRef Path, bool Direct) {
  if (Modules == MFDK_All || (Modules == MFDK_Direct && Direct))
    Report.add(DependencyKind::Mod, Path);
}

void NocturneDependencyCollector::noteModuleFiles(const ASTUnit &AST) {
  IntrusiveRefCntPtr<ASTReader> Reader = AST.getASTReader();
  if (!Reader)
    return;
  // 入力のファイルは、読み手の主のモジュール（ModuleManager の最初）である。
  serialization::ModuleManager &Loaded = Reader->getModuleManager();
  serialization::ModuleFile &Input = Loaded.getPrimaryModule();
  for (serialization::ModuleFile &MF : Loaded)
    if (isModuleKind(MF.Kind) && !MF.FileName.isInMemory())
      noteModuleFile(MF.FileName, MF.ImportedBy.contains(&Input));
}

bool NocturneDependencyCollector::write(DiagnosticsEngine &Diags) const {
  // 報告は、主出力と同じくコンパイラーの出力である。cc1 の入出力の囲いは入力の読みを VFS に限るための物で、
  // 出力のファイルを開く所は囲いの外で行う。
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  if (llvm::Error E = Report.write(File)) {
    Diags.Report(diag::err_fe_nocturne_deps) << llvm::toString(std::move(E));
    return false;
  }
  return true;
}
