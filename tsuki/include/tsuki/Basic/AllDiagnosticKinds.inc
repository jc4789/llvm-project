//===--- AllDiagnosticKinds.inc----------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Defines the Diagnostic IDs in ID sorted order. The order is dictated by
/// the enum in DiagnosticIDs.h#L49-L65.
///
//===----------------------------------------------------------------------===//

// Turn off tsuki-format, as the order of the includes are important to make
// sure tables based on Diagnostic IDs are partitioned/sorted based on
// DiagID.

// tsuki-format off
#include "tsuki/Basic/DiagnosticCommonKinds.inc"
#include "tsuki/Basic/DiagnosticDriverKinds.inc"
#include "tsuki/Basic/DiagnosticFrontendKinds.inc"
#include "tsuki/Basic/DiagnosticSerializationKinds.inc"
#include "tsuki/Basic/DiagnosticLexKinds.inc"
#include "tsuki/Basic/DiagnosticParseKinds.inc"
#include "tsuki/Basic/DiagnosticASTKinds.inc"
#include "tsuki/Basic/DiagnosticCommentKinds.inc"
#include "tsuki/Basic/DiagnosticCrossTUKinds.inc"
#include "tsuki/Basic/DiagnosticSemaKinds.inc"
#include "tsuki/Basic/DiagnosticAnalysisKinds.inc"
#include "tsuki/Basic/DiagnosticRefactoringKinds.inc"
#include "tsuki/Basic/DiagnosticInstallAPIKinds.inc"
#include "tsuki/Basic/DiagnosticTrapKinds.inc"
// tsuki-format on
