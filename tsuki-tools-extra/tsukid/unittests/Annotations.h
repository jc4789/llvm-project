//===--- Annotations.h - Annotated source code for tests ---------*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
// A tsukid-specific version of llvm/Testing/Annotations/Annotations.h, replaces
// offsets and offset-based ranges with types from the LSP protocol.
//===---------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKID_UNITTESTS_ANNOTATIONS_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKID_UNITTESTS_ANNOTATIONS_H

#include "Protocol.h"
#include "llvm/Testing/Annotations/Annotations.h"

namespace tsuki {
namespace tsukid {

/// Same as llvm::Annotations, but adjusts functions to LSP-specific types for
/// positions and ranges.
class Annotations : public llvm::Annotations {
  using Base = llvm::Annotations;

public:
  using llvm::Annotations::Annotations;

  Position point(llvm::StringRef Name = "") const;
  std::pair<Position, llvm::StringRef>
  pointWithPayload(llvm::StringRef Name = "") const;
  std::vector<Position> points(llvm::StringRef Name = "") const;
  std::vector<std::pair<Position, llvm::StringRef>>
  pointsWithPayload(llvm::StringRef Name = "") const;

  tsukid::Range range(llvm::StringRef Name = "") const;
  std::pair<tsukid::Range, llvm::StringRef>
  rangeWithPayload(llvm::StringRef Name = "") const;
  std::vector<tsukid::Range> ranges(llvm::StringRef Name = "") const;
  std::vector<std::pair<tsukid::Range, llvm::StringRef>>
  rangesWithPayload(llvm::StringRef Name = "") const;
};

} // namespace tsukid
} // namespace tsuki

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKID_UNITTESTS_ANNOTATIONS_H
