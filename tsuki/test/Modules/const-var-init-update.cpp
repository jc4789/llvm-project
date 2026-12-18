// RUN: %tsuki_cc1 -std=c++1z -fmodules %s -verify
// expected-no-diagnostics

#pragma tsuki module build std
module std { module limits {} module other {} }
#pragma tsuki module contents
#pragma tsuki module begin std.limits
template<typename T> struct numeric_limits {
  static constexpr T __max = 5;
  static constexpr T max() { return __max; }
};
#pragma tsuki module end
#pragma tsuki module begin std.other
inline void f() { numeric_limits<int> nl; }
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build module_b
module module_b {}
#pragma tsuki module contents
#pragma tsuki module begin module_b
#pragma tsuki module import std.limits
constexpr int a = numeric_limits<int>::max();
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module import std.limits
#pragma tsuki module import module_b
constexpr int b = a;
static_assert(b == 5);
