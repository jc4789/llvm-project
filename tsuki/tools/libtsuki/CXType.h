//===- CXTypes.h - Routines for manipulating CXTypes ----------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file defines routines for manipulating CXCursors.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_LIBTSUKI_CXTYPE_H
#define LLVM_TSUKI_TOOLS_LIBTSUKI_CXTYPE_H

#include "tsuki-c/Index.h"
#include "tsuki/AST/Type.h"

namespace tsuki {
namespace cxtype {
  
CXType MakeCXType(QualType T, CXTranslationUnit TU);
  
}} // end namespace tsuki::cxtype
#endif
