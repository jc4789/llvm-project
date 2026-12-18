// RUN: %tsuki_cc1 -fmodules -verify %s
// RUN: %tsuki_cc1 -fmodules -std=c++26 -verify %s
// expected-no-diagnostics

#pragma tsuki module build M
module M {}
#pragma tsuki module contents
#pragma tsuki module begin M
struct A {
  A();
  ~A() { delete p; } // expected-warning {{'delete' applied to a pointer that was allocated with 'new[]'}}
  int *p;
};
inline A::A() : p(new int[32]) {} // expected-note {{allocated}}
struct B {
  B();
  ~B() { delete p; }
  int *p;
};
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module import M
B::B() : p(new int[32]) {}
