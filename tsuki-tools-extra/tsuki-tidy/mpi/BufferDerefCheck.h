//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MPI_BUFFERDEREFCHECK_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MPI_BUFFERDEREFCHECK_H

#include "../TsukiTidyCheck.h"
#include "tsuki/StaticAnalyzer/Checkers/MPIFunctionClassifier.h"
#include <optional>

namespace tsuki::tidy::mpi {

/// This check verifies if a buffer passed to an MPI (Message Passing Interface)
/// function is sufficiently dereferenced. Buffers should be passed as a single
/// pointer or array. As MPI function signatures specify void * for their buffer
/// types, insufficiently dereferenced buffers can be passed, like for example
/// as double pointers or multidimensional arrays, without a compiler warning
/// emitted.
///
/// For the user-facing documentation see:
/// https://tsuki.llvm.org/extra/tsuki-tidy/checks/mpi/buffer-deref.html
class BufferDerefCheck : public TsukiTidyCheck {
public:
  BufferDerefCheck(StringRef Name, TsukiTidyContext *Context)
      : TsukiTidyCheck(Name, Context) {}
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  void onEndOfTranslationUnit() override;

private:
  /// Checks for all buffers in an MPI call if they are sufficiently
  /// dereferenced.
  ///
  /// \param BufferTypes buffer types
  /// \param BufferExprs buffer arguments as expressions
  void checkBuffers(ArrayRef<const Type *> BufferTypes,
                    ArrayRef<const Expr *> BufferExprs);

  enum class IndirectionType : unsigned char { Pointer, Array };

  std::optional<ento::mpi::MPIFunctionClassifier> FuncClassifier;
};

} // namespace tsuki::tidy::mpi

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_MPI_BUFFERDEREFCHECK_H
