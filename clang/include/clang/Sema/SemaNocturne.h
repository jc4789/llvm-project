//===----- SemaNocturne.h - Semantic analysis of the Nocturne dialect -----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// The rules of the Nocturne dialect of C and C++ (clang/docs/
/// NocturneDialect.md): its attributes, its builtin functions and its asm
/// statement.
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_SEMANOCTURNE_H
#define LLVM_CLANG_SEMA_SEMANOCTURNE_H

#include "clang/AST/ASTFwd.h"
#include "clang/AST/StmtNocturne.h"
#include "clang/Basic/SourceLocation.h"
#include "clang/Sema/Ownership.h"
#include "clang/Sema/SemaBase.h"
#include <optional>
#include <utility>

namespace clang {
class ParsedAttr;

class SemaNocturne : public SemaBase {
public:
  SemaNocturne(Sema &S);

  // Declaration attributes.
  void handleInlineAttr(Decl *D, const ParsedAttr &AL);
  void handlePackedAttr(Decl *D, const ParsedAttr &AL);
  void handleNakedAttr(Decl *D, const ParsedAttr &AL);
  void handleNoStackGuardAttr(Decl *D, const ParsedAttr &AL);
  void handleReturnsTwiceAttr(Decl *D, const ParsedAttr &AL);
  void handleColdAttr(Decl *D, const ParsedAttr &AL);
  void handleOptimizeAttr(Decl *D, const ParsedAttr &AL);
  void handleFormatAttr(Decl *D, const ParsedAttr &AL);

  // [[nocturne::tail]] on a return statement.
  Attr *handleTailAttr(Stmt *St, const ParsedAttr &AL, SourceRange Range);

  /// Checks a call of a builtin function of the dialect that has rules of its
  /// own. Returns the checked call (which can be another expression than the
  /// call), an invalid result after diagnosing, or nothing where the builtin
  /// has no such rules.
  std::optional<ExprResult> CheckBuiltinFunctionCall(unsigned BuiltinID,
                                                     CallExpr *TheCall);

  /// nocturne_convert(Value, Type).
  ExprResult ActOnConvertExpr(SourceLocation KeywordLoc, Expr *Value,
                              ParsedType Type, SourceLocation RParenLoc);
  /// The same with the type resolved; template instantiation rebuilds through
  /// it.
  ExprResult BuildConvertExpr(SourceLocation KeywordLoc, Expr *Value,
                              TypeSourceInfo *Type, SourceLocation RParenLoc);

  /// One operand as the parser read it.
  struct ParsedAsmOperand {
    /// How the place is written.
    enum PlaceForm : uint8_t {
      /// One word: a class (`reg`, `vector`, `immediate`) or a register.
      Word,
      /// `immediate | reg`.
      ImmediateOrGeneral,
      /// `condition(Place)`.
      Condition,
    };

    NocturneAsmStmt::OperandKind Kind;
    /// The register class, the register's name, or the condition's; null for
    /// `immediate | reg`.
    IdentifierInfo *Place;
    SourceLocation KindLoc, PlaceLoc;
    Expr *Value;
    PlaceForm Form = Word;
  };

  /// asm("template", operands...);
  StmtResult ActOnAsmStmt(SourceLocation AsmLoc, Expr *Template,
                          MutableArrayRef<ParsedAsmOperand> Operands,
                          ArrayRef<std::pair<IdentifierInfo *, SourceLocation>>
                              Clobbers,
                          SourceLocation RParenLoc);

  /// The body of a [[nocturne::naked]] function: asm statements without
  /// operands.
  bool isNakedBodyStatement(const Stmt *S);
};
} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMANOCTURNE_H
