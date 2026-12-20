//===--- StmtNocturne.cpp - Statements of the Nocturne dialect ------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/AST/StmtNocturne.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "llvm/ADT/StringExtras.h"

using namespace clang;

NocturneAsmStmt::NocturneAsmStmt(const ASTContext &C, SourceLocation AsmLoc,
                                 StringLiteral *Template,
                                 ArrayRef<Operand> Ops,
                                 ArrayRef<Expr *> Values,
                                 ArrayRef<Clobber> Clobs,
                                 SourceLocation RParenLoc)
    : Stmt(NocturneAsmStmtClass), AsmLoc(AsmLoc), RParenLoc(RParenLoc),
      NumOperands(Ops.size()), NumClobbers(Clobs.size()) {
  assert(Ops.size() == Values.size());
  Exprs = new (C) Stmt *[NumOperands + 1];
  Exprs[0] = Template;
  llvm::copy(Values, Exprs + 1);
  Operands = new (C) Operand[NumOperands];
  llvm::copy(Ops, Operands);
  Clobbers = new (C) Clobber[NumClobbers];
  llvm::copy(Clobs, Clobbers);
}

NocturneAsmStmt::NocturneAsmStmt(const ASTContext &C, unsigned NumOperands,
                                 unsigned NumClobbers, EmptyShell Empty)
    : Stmt(NocturneAsmStmtClass, Empty), NumOperands(NumOperands),
      NumClobbers(NumClobbers) {
  Exprs = new (C) Stmt *[NumOperands + 1]();
  Operands = new (C) Operand[NumOperands]();
  Clobbers = new (C) Clobber[NumClobbers]();
}

NocturneAsmStmt *NocturneAsmStmt::Create(const ASTContext &C,
                                         SourceLocation AsmLoc,
                                         StringLiteral *Template,
                                         ArrayRef<Operand> Operands,
                                         ArrayRef<Expr *> Values,
                                         ArrayRef<Clobber> Clobbers,
                                         SourceLocation RParenLoc) {
  return new (C) NocturneAsmStmt(C, AsmLoc, Template, Operands, Values,
                                 Clobbers, RParenLoc);
}

NocturneAsmStmt *NocturneAsmStmt::CreateEmpty(const ASTContext &C,
                                              unsigned NumOperands,
                                              unsigned NumClobbers) {
  return new (C) NocturneAsmStmt(C, NumOperands, NumClobbers, EmptyShell());
}

StringRef NocturneAsmStmt::getOperandName(const Expr *Value) {
  if (!Value)
    return StringRef();
  const auto *Ref = dyn_cast<DeclRefExpr>(Value->IgnoreParenImpCasts());
  if (!Ref || !Ref->getDecl()->getIdentifier())
    return StringRef();
  return Ref->getDecl()->getName();
}

int NocturneAsmStmt::findOperand(StringRef Reference,
                                 ArrayRef<const Expr *> Values) {
  if (Reference.empty())
    return -1;
  if (llvm::isDigit(Reference.front())) {
    // A position: decimal, without a sign, a leading zero or a space.
    if (!llvm::all_of(Reference, llvm::isDigit) ||
        (Reference.size() > 1 && Reference.front() == '0'))
      return -1;
    size_t Index;
    if (Reference.getAsInteger(10, Index) || Index >= Values.size())
      return -1;
    return static_cast<int>(Index);
  }
  // A name. Two operands of one name make the name stand for neither.
  int Found = -1;
  for (size_t I = 0; I != Values.size(); ++I) {
    if (getOperandName(Values[I]) != Reference)
      continue;
    if (Found != -1)
      return -1;
    Found = static_cast<int>(I);
  }
  return Found;
}

NocturneAsmStmt::TemplateError NocturneAsmStmt::parseTemplate(
    StringRef Template, llvm::function_ref<int(StringRef)> FindOperand,
    SmallVectorImpl<TemplatePiece> &Pieces, size_t &ErrorOffset) {
  Pieces.clear();
  size_t TextStart = 0;
  auto FlushText = [&](size_t End) {
    if (End > TextStart)
      Pieces.push_back({Template.slice(TextStart, End), -1});
  };
  for (size_t I = 0, E = Template.size(); I != E;) {
    char C = Template[I];
    if (C == '$') {
      ErrorOffset = I;
      return TemplateError::Dollar;
    }
    if (C != '{' && C != '}') {
      ++I;
      continue;
    }
    // {{ and }} are the braces themselves.
    if (I + 1 != E && Template[I + 1] == C) {
      FlushText(I + 1);
      I += 2;
      TextStart = I;
      continue;
    }
    if (C == '}') {
      ErrorOffset = I;
      return TemplateError::StrayClose;
    }
    size_t Close = Template.find('}', I + 1);
    if (Close == StringRef::npos) {
      ErrorOffset = I;
      return TemplateError::Unclosed;
    }
    StringRef Reference = Template.slice(I + 1, Close);
    if (Reference.empty() ||
        !llvm::all_of(Reference, [](char R) {
          return llvm::isAlnum(R) || R == '_';
        })) {
      ErrorOffset = I;
      return TemplateError::Malformed;
    }
    int Operand = FindOperand(Reference);
    if (Operand < 0) {
      ErrorOffset = I;
      return TemplateError::UnknownOperand;
    }
    FlushText(I);
    Pieces.push_back({Reference, Operand});
    I = Close + 1;
    TextStart = I;
  }
  FlushText(Template.size());
  return TemplateError::None;
}

NocturneAsmStmt::TemplateError
NocturneAsmStmt::parseTemplate(SmallVectorImpl<TemplatePiece> &Pieces,
                               size_t &ErrorOffset) const {
  SmallVector<const Expr *, 8> Values;
  for (unsigned I = 0; I != NumOperands; ++I)
    Values.push_back(getOperandExpr(I));
  return parseTemplate(
      getTemplate()->getString(),
      [&](StringRef Reference) { return findOperand(Reference, Values); },
      Pieces, ErrorOffset);
}
