//===----- SemaM68k.h ------ M68k target-specific routines ----*- C++ -*---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// This file declares semantic analysis functions specific to M68k.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_SEMA_SEMAM68K_H
#define LLVM_TSUKI_SEMA_SEMAM68K_H

#include "tsuki/AST/ASTFwd.h"
#include "tsuki/Sema/SemaBase.h"

namespace tsuki {
class ParsedAttr;

class SemaM68k : public SemaBase {
public:
  SemaM68k(Sema &S);

  void handleInterruptAttr(Decl *D, const ParsedAttr &AL);
};
} // namespace tsuki

#endif // LLVM_TSUKI_SEMA_SEMAM68K_H
