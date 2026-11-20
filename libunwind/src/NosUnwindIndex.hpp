//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//
//  .NOS のイメージのアンワインドの索引（common/nos.h の struct nos_unwind、
//  docs/nos.md の 5.6）で FDE を引く。索引は関数の先頭の昇順で、関数の先頭と
//  FDE の場所は、どちらもイメージのベースからのオフセット。
//
//===----------------------------------------------------------------------===//

#ifndef __NOSUNWINDINDEX_HPP__
#define __NOSUNWINDINDEX_HPP__

#include <stddef.h>

#include <nos.h>

#include "libunwind.h"

#include "DwarfParser.hpp"

namespace libunwind {

template <typename A> class NosUnwindIndex {
public:
  typedef typename A::pint_t pint_t;

  template <typename R>
  static bool findFDE(A &addressSpace, typename R::link_hardened_reg_arg_t pc,
                      pint_t base, pint_t index, size_t indexBytes,
                      typename CFI_Parser<A>::FDE_Info *fdeInfo,
                      typename CFI_Parser<A>::CIE_Info *cieInfo);
};

template <typename A>
template <typename R>
bool NosUnwindIndex<A>::findFDE(A &addressSpace,
                                typename R::link_hardened_reg_arg_t pc,
                                pint_t base, pint_t index, size_t indexBytes,
                                typename CFI_Parser<A>::FDE_Info *fdeInfo,
                                typename CFI_Parser<A>::CIE_Info *cieInfo) {
  const size_t entry = sizeof(struct nos_unwind);
  if (pc < base)
    return false;
  pint_t offset = pc - base;
  // 先頭が offset 以下の項の数（索引は先頭の昇順）。
  size_t low = 0, high = indexBytes / entry;
  while (low < high) {
    size_t mid = low + (high - low) / 2;
    if (addressSpace.get32(index + mid * entry +
                           offsetof(struct nos_unwind, start)) <= offset)
      low = mid + 1;
    else
      high = mid;
  }
  if (low == 0)
    return false;
  pint_t item = index + (low - 1) * entry;
  pint_t fde = base + addressSpace.get32(item + offsetof(struct nos_unwind, fde));
  const char *message =
      CFI_Parser<A>::decodeFDE(addressSpace, fde, fdeInfo, cieInfo);
  if (message != NULL) {
    _LIBUNWIND_DEBUG_LOG("NosUnwindIndex::findFDE: bad fde: %s", message);
    return false;
  }
  return pc >= fdeInfo->pcStart && pc < fdeInfo->pcEnd;
}

} // namespace libunwind

#endif // __NOSUNWINDINDEX_HPP__
