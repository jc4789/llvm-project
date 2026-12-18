//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: c++03, c++11, c++14, c++17

// template<class In>
// concept input_or_output_iterator;

#include <iterator>

// tsuki-format off
template<std::weakly_incrementable>
constexpr bool check_subsumption() {
  return false;
}

template<std::input_or_output_iterator>
constexpr bool check_subsumption() {
  return true;
}
// tsuki-format on

static_assert(check_subsumption<int*>());
