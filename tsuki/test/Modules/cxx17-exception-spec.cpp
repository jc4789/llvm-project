// RUN: %tsuki_cc1 -fmodules -fmodules-local-submodule-visibility -fno-modules-error-recovery -fno-spell-checking -verify -std=c++17 %s

#pragma tsuki module build a
module a {}
#pragma tsuki module contents
#pragma tsuki module begin a
constexpr bool return_true() { return true; }
struct X {
  static void f() noexcept(return_true());
};
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build b
module b {}
#pragma tsuki module contents
#pragma tsuki module begin b
#pragma tsuki module import a
using T = decltype(return_true() && noexcept(X::f()));
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module import a
#pragma tsuki module import b

// Trigger import of return_true and then X::f in the same pass. This causes
// the type of X::f to be loaded while we have a pending body for return_true,
// which means evaluation of its exception specification at that point would
// fail.
T t;

static_assert(noexcept(X().f()));

// expected-no-diagnostics
