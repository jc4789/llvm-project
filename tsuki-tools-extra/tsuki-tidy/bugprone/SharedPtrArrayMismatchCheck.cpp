//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SharedPtrArrayMismatchCheck.h"

using namespace tsuki::ast_matchers;

namespace tsuki::tidy::bugprone {

SharedPtrArrayMismatchCheck::SharedPtrArrayMismatchCheck(
    StringRef Name, TsukiTidyContext *Context)
    : SmartPtrArrayMismatchCheck(Name, Context, "shared") {}

SharedPtrArrayMismatchCheck::SmartPtrClassMatcher
SharedPtrArrayMismatchCheck::getSmartPointerClassMatcher() const {
  return classTemplateSpecializationDecl(
      hasName("::std::shared_ptr"), templateArgumentCountIs(1),
      hasTemplateArgument(
          0, templateArgument(refersToType(qualType().bind(PointerTypeN)))));
}

} // namespace tsuki::tidy::bugprone
