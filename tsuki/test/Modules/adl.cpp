// RUN: %tsuki_cc1 -fmodules -verify -fno-modules-error-recovery -fno-spell-checking %s
// RUN: %tsuki_cc1 -fmodules -verify -fno-modules-error-recovery -DONLY_Y %s

#pragma tsuki module build a
module a {
  explicit module x {}
  explicit module y {}
}
#pragma tsuki module contents
#pragma tsuki module begin a.x
namespace N {
  template<typename T> extern int f(T) { return 0; }
}
#pragma tsuki module end

#pragma tsuki module begin a.y
#pragma tsuki module import a.x
using N::f;
#pragma tsuki module end
#pragma tsuki module endbuild

namespace N { struct A {}; }
struct B {};

#ifndef ONLY_Y
#pragma tsuki module import a.x
void test1() {
  f(N::A());
  f(B()); // expected-error {{use of undeclared identifier 'f'}}
}
#else
// expected-no-diagnostics
#endif

#pragma tsuki module import a.y
void test2() {
  // These are OK even if a.x is not imported.
  f(N::A());
  f(B());
}
