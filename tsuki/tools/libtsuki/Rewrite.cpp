//===- Rewrite.cpp --------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "tsuki-c/Rewrite.h"
#include "CXSourceLocation.h"
#include "CXTranslationUnit.h"
#include "tsuki/Basic/SourceManager.h"
#include "tsuki/Frontend/ASTUnit.h"
#include "tsuki/Rewrite/Core/Rewriter.h"

CXRewriter tsuki_CXRewriter_create(CXTranslationUnit TU) {
  if (tsuki::cxtu::isNotUsableTU(TU)) {
    LOG_BAD_TU(TU);
    return {};
  }
  tsuki::ASTUnit *AU = tsuki::cxtu::getASTUnit(TU);
  assert(AU);
  return reinterpret_cast<CXRewriter>(
      new tsuki::Rewriter(AU->getSourceManager(), AU->getLangOpts()));
}

void tsuki_CXRewriter_insertTextBefore(CXRewriter Rew, CXSourceLocation Loc,
                            const char *Insert) {
  assert(Rew);
  tsuki::Rewriter &R = *reinterpret_cast<tsuki::Rewriter *>(Rew);
  R.InsertTextBefore(tsuki::cxloc::translateSourceLocation(Loc), Insert);
}

void tsuki_CXRewriter_replaceText(CXRewriter Rew, CXSourceRange ToBeReplaced,
                       const char *Replacement) {
  assert(Rew);
  tsuki::Rewriter &R = *reinterpret_cast<tsuki::Rewriter *>(Rew);
  R.ReplaceText(tsuki::cxloc::translateCXRangeToCharRange(ToBeReplaced),
                Replacement);
}

void tsuki_CXRewriter_removeText(CXRewriter Rew, CXSourceRange ToBeRemoved) {
  assert(Rew);
  tsuki::Rewriter &R = *reinterpret_cast<tsuki::Rewriter *>(Rew);
  R.RemoveText(tsuki::cxloc::translateCXRangeToCharRange(ToBeRemoved));
}

int tsuki_CXRewriter_overwriteChangedFiles(CXRewriter Rew) {
  assert(Rew);
  tsuki::Rewriter &R = *reinterpret_cast<tsuki::Rewriter *>(Rew);
  return R.overwriteChangedFiles();
}

void tsuki_CXRewriter_writeMainFileToStdOut(CXRewriter Rew) {
  assert(Rew);
  tsuki::Rewriter &R = *reinterpret_cast<tsuki::Rewriter *>(Rew);
  R.getEditBuffer(R.getSourceMgr().getMainFileID()).write(llvm::outs());
}

void tsuki_CXRewriter_dispose(CXRewriter Rew) {
  if (Rew)
    delete reinterpret_cast<tsuki::Rewriter *>(Rew);
}
