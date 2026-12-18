//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MPI_TYPEMISMATCHCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MPI_TYPEMISMATCHCHECK_H

#include "../TsukiTidyCheck.h"
#include "tsuki/ASTMatchers/ASTMatchFinder.h"
#include "tsuki/StaticAnalyzer/Checkers/MPIFunctionClassifier.h"
#include <optional>

namespace tsuki::tidy::mpi {

/// This check verifies if buffer type and MPI (Message Passing Interface)
/// datatype pairs match. All MPI datatypes defined by the MPI standard (3.1)
/// are verified by this check. User defined typedefs, custom MPI datatypes and
/// null pointer constants are skipped, in the course of verification.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/mpi/type-mismatch.html
class TypeMismatchCheck : public TsukiTidyCheck {
public:
  TypeMismatchCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}

  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;

  void onEndOfTranslationUnit() override;

private:
  /// Check if the buffer type MPI datatype pairs match.
  ///
  /// \param BufferTypes buffer types
  /// \param BufferExprs buffer arguments as expressions
  /// \param MPIDatatypes MPI datatype
  /// \param LO language options
  void checkArguments(ArrayRef<const Type *> BufferTypes,
                      ArrayRef<const Expr *> BufferExprs,
                      ArrayRef<StringRef> MPIDatatypes, const LangOptions &LO);

  std::optional<ento::mpi::MPIFunctionClassifier> FuncClassifier;
};

} // namespace tsuki::tidy::mpi

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MPI_TYPEMISMATCHCHECK_H
