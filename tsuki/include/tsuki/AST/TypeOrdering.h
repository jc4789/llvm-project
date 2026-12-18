//===-------------- TypeOrdering.h - Total ordering for types ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Allows QualTypes to be sorted and hence used in maps and sets.
///
/// Defines tsuki::QualTypeOrdering, a total ordering on tsuki::QualType,
/// and hence enables QualType values to be sorted and to be used in
/// std::maps, std::sets, llvm::DenseMaps, and llvm::DenseSets.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_AST_TYPEORDERING_H
#define LLVM_TSUKI_AST_TYPEORDERING_H

#include "tsuki/AST/CanonicalType.h"
#include "tsuki/AST/Type.h"
#include <functional>

namespace tsuki {

/// Function object that provides a total ordering on QualType values.
struct QualTypeOrdering {
  bool operator()(QualType T1, QualType T2) const {
    return std::less<void*>()(T1.getAsOpaquePtr(), T2.getAsOpaquePtr());
  }
};

}

namespace llvm {

  template<> struct DenseMapInfo<tsuki::QualType> {
    static unsigned getHashValue(tsuki::QualType Val) {
      return (unsigned)((uintptr_t)Val.getAsOpaquePtr()) ^
            ((unsigned)((uintptr_t)Val.getAsOpaquePtr() >> 9));
    }

    static bool isEqual(tsuki::QualType LHS, tsuki::QualType RHS) {
      return LHS == RHS;
    }
  };

  template<> struct DenseMapInfo<tsuki::CanQualType> {
    static unsigned getHashValue(tsuki::CanQualType Val) {
      return (unsigned)((uintptr_t)Val.getAsOpaquePtr()) ^
      ((unsigned)((uintptr_t)Val.getAsOpaquePtr() >> 9));
    }

    static bool isEqual(tsuki::CanQualType LHS, tsuki::CanQualType RHS) {
      return LHS == RHS;
    }
  };
}

#endif
