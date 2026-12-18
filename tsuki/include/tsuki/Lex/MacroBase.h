//===--- MacroBase.h - Forward declarations for macros ----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Forward-declares types that need PointerLikeTypeTraits.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_LEX_MACROBASE_H
#define LLVM_TSUKI_LEX_MACROBASE_H

#include "llvm/Support/PointerLikeTypeTraits.h"

namespace tsuki {
class MacroInfo;
} // namespace tsuki

namespace llvm {
template <> struct PointerLikeTypeTraits<::tsuki::MacroInfo *> {
  static inline void *getAsVoidPointer(::tsuki::MacroInfo *P) { return P; }
  static inline ::tsuki::MacroInfo *getFromVoidPointer(void *P) {
    return static_cast<::tsuki::MacroInfo *>(P);
  }
  static constexpr int NumLowBitsAvailable = 2;
};

template <> struct PointerLikeTypeTraits<const ::tsuki::MacroInfo *> {
  static inline const void *getAsVoidPointer(const ::tsuki::MacroInfo *P) {
    return P;
  }
  static inline const ::tsuki::MacroInfo *getFromVoidPointer(const void *P) {
    return static_cast<const ::tsuki::MacroInfo *>(P);
  }
  static constexpr int NumLowBitsAvailable = 2;
};
} // namespace llvm

#endif // LLVM_TSUKI_LEX_MACROBASE_H
