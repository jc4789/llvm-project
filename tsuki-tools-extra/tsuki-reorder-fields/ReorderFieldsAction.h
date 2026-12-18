//===-- tools/extra/tsuki-reorder-fields/ReorderFieldsAction.h -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// This file contains the declarations of the ReorderFieldsAction class and
/// the FieldPosition struct.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_REORDER_FIELDS_ACTION_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_REORDER_FIELDS_ACTION_H

#include "tsuki/Tooling/Refactoring.h"

namespace tsuki {
class ASTConsumer;

namespace reorder_fields {

class ReorderFieldsAction {
  llvm::StringRef RecordName;
  llvm::ArrayRef<std::string> DesiredFieldsOrder;
  std::map<std::string, tooling::Replacements> &Replacements;

public:
  ReorderFieldsAction(
      llvm::StringRef RecordName,
      llvm::ArrayRef<std::string> DesiredFieldsOrder,
      std::map<std::string, tooling::Replacements> &Replacements)
      : RecordName(RecordName), DesiredFieldsOrder(DesiredFieldsOrder),
        Replacements(Replacements) {}

  ReorderFieldsAction(const ReorderFieldsAction &) = delete;
  ReorderFieldsAction &operator=(const ReorderFieldsAction &) = delete;

  std::unique_ptr<ASTConsumer> newASTConsumer();
};
} // namespace reorder_fields
} // namespace tsuki

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_REORDER_FIELDS_ACTION_H
