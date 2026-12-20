//===--- StmtNocturne.h - Statements of the Nocturne dialect ----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// The asm statement of the Nocturne dialect (clang/docs/NocturneDialect.md):
///
///   asm("template", in(place) value, out(place) object, inout(place) object,
///       clobber(register, ...));
///
/// The template is the assembler's text. {N} stands for operand N (counted
/// from 0 in the order written) and {name} for the operand whose expression
/// is the object `name`; {{ and }} are the braces themselves.
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_STMTNOCTURNE_H
#define LLVM_CLANG_AST_STMTNOCTURNE_H

#include "clang/AST/Expr.h"
#include "clang/AST/Stmt.h"
#include "clang/Basic/IdentifierTable.h"
#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"

namespace clang {
class ASTContext;

class NocturneAsmStmt final : public Stmt {
public:
  /// When the instructions read and write the operand.
  enum OperandKind : uint8_t {
    /// Read before the instructions run.
    In,
    /// Written by the instructions. It can be written before the inputs are
    /// read, so it shares a register with no input.
    Out,
    /// Read before the instructions run and written by them, in one place.
    InOut,
  };

  /// Where the operand is while the instructions run.
  enum PlaceKind : uint8_t {
    /// A general register the compiler chooses.
    General,
    /// A vector register the compiler chooses.
    Vector,
    /// A constant in the instruction (inputs only).
    Immediate,
    /// The register the operand names.
    Register,
    /// A constant in the instruction when the value is one the instruction can
    /// carry, a general register the compiler chooses otherwise (inputs only).
    ImmediateOrGeneral,
    /// Whether a condition of the target's flags holds after the instructions
    /// (outputs only, into a bool). PlaceName is the condition.
    Condition,
  };

  struct Operand {
    OperandKind Kind;
    PlaceKind Place;
    /// The place as written: `reg`, `vector`, `immediate`, the register, or
    /// the condition. Null for `immediate | reg`.
    IdentifierInfo *PlaceName;
    SourceLocation KindLoc, PlaceLoc;
  };

  struct Clobber {
    IdentifierInfo *Register;
    SourceLocation Loc;
  };

  /// A part of the template: text, or (Operand >= 0) a reference to an operand.
  struct TemplatePiece {
    StringRef Text;
    int Operand = -1;
  };

  enum class TemplateError {
    None,
    /// A '{' without its '}'.
    Unclosed,
    /// A '}' that closes nothing.
    StrayClose,
    /// Braces around something that is not a number or a name.
    Malformed,
    /// A number or name that is not an operand.
    UnknownOperand,
    /// A '$': the assembler's text cannot carry one.
    Dollar,
    /// A null character.
    Nul,
  };

private:
  friend class ASTStmtReader;

  SourceLocation AsmLoc, RParenLoc;
  unsigned NumOperands = 0;
  unsigned NumClobbers = 0;
  /// The template, then the operands' expressions.
  Stmt **Exprs = nullptr;
  Operand *Operands = nullptr;
  Clobber *Clobbers = nullptr;

  NocturneAsmStmt(const ASTContext &C, SourceLocation AsmLoc,
                  StringLiteral *Template, ArrayRef<Operand> Operands,
                  ArrayRef<Expr *> Values, ArrayRef<Clobber> Clobbers,
                  SourceLocation RParenLoc);
  NocturneAsmStmt(const ASTContext &C, unsigned NumOperands,
                  unsigned NumClobbers, EmptyShell Empty);

public:
  static NocturneAsmStmt *Create(const ASTContext &C, SourceLocation AsmLoc,
                                 StringLiteral *Template,
                                 ArrayRef<Operand> Operands,
                                 ArrayRef<Expr *> Values,
                                 ArrayRef<Clobber> Clobbers,
                                 SourceLocation RParenLoc);
  static NocturneAsmStmt *CreateEmpty(const ASTContext &C,
                                      unsigned NumOperands,
                                      unsigned NumClobbers);

  SourceLocation getAsmLoc() const { return AsmLoc; }
  SourceLocation getRParenLoc() const { return RParenLoc; }
  SourceLocation getBeginLoc() const LLVM_READONLY { return AsmLoc; }
  SourceLocation getEndLoc() const LLVM_READONLY { return RParenLoc; }

  StringLiteral *getTemplate() { return cast<StringLiteral>(Exprs[0]); }
  const StringLiteral *getTemplate() const {
    return cast<StringLiteral>(Exprs[0]);
  }

  unsigned getNumOperands() const { return NumOperands; }
  ArrayRef<Operand> operands() const { return {Operands, NumOperands}; }
  Expr *getOperandExpr(unsigned I) {
    assert(I < NumOperands);
    return cast<Expr>(Exprs[I + 1]);
  }
  const Expr *getOperandExpr(unsigned I) const {
    return const_cast<NocturneAsmStmt *>(this)->getOperandExpr(I);
  }
  ArrayRef<Clobber> clobbers() const { return {Clobbers, NumClobbers}; }

  /// The name {name} finds the operand by: the object the operand's
  /// expression names, or an empty string where the expression is no name.
  static StringRef getOperandName(const Expr *Value);

  /// Splits \p Template into its pieces. \p FindOperand returns the operand a
  /// reference (the text between the braces) stands for, or -1. On an error
  /// \p ErrorOffset is the byte the error is at.
  static TemplateError
  parseTemplate(StringRef Template,
                llvm::function_ref<int(StringRef)> FindOperand,
                SmallVectorImpl<TemplatePiece> &Pieces, size_t &ErrorOffset);

  /// parseTemplate with this statement's operands.
  TemplateError parseTemplate(SmallVectorImpl<TemplatePiece> &Pieces,
                              size_t &ErrorOffset) const;

  /// The operand a reference stands for among \p Values, or -1.
  static int findOperand(StringRef Reference, ArrayRef<const Expr *> Values);

  child_range children() { return child_range(Exprs, Exprs + NumOperands + 1); }
  const_child_range children() const {
    return const_child_range(Exprs, Exprs + NumOperands + 1);
  }

  static bool classof(const Stmt *T) {
    return T->getStmtClass() == NocturneAsmStmtClass;
  }
};

} // namespace clang

#endif // LLVM_CLANG_AST_STMTNOCTURNE_H
