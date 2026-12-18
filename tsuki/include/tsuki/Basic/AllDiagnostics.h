//===--- AllDiagnostics.h - Aggregate Diagnostic headers --------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Includes all the separate Diagnostic headers & some related helpers.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_BASIC_ALLDIAGNOSTICS_H
#define LLVM_TSUKI_BASIC_ALLDIAGNOSTICS_H

#include "tsuki/Basic/DiagnosticAST.h"
#include "tsuki/Basic/DiagnosticAnalysis.h"
#include "tsuki/Basic/DiagnosticComment.h"
#include "tsuki/Basic/DiagnosticCrossTU.h"
#include "tsuki/Basic/DiagnosticDriver.h"
#include "tsuki/Basic/DiagnosticFrontend.h"
#include "tsuki/Basic/DiagnosticInstallAPI.h"
#include "tsuki/Basic/DiagnosticLex.h"
#include "tsuki/Basic/DiagnosticParse.h"
#include "tsuki/Basic/DiagnosticRefactoring.h"
#include "tsuki/Basic/DiagnosticSema.h"
#include "tsuki/Basic/DiagnosticSerialization.h"
#include "tsuki/Basic/DiagnosticTrap.h"

namespace tsuki {
template <size_t SizeOfStr, typename FieldType> class StringSizerHelper {
  static_assert(SizeOfStr <= FieldType(~0U), "Field too small!");

public:
  enum { Size = SizeOfStr };
};
} // end namespace tsuki

#define STR_SIZE(str, fieldTy)                                                 \
  tsuki::StringSizerHelper<sizeof(str) - 1, fieldTy>::Size

#endif
