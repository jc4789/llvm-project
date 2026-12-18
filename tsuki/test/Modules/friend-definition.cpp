// RUN: %tsuki_cc1 -fmodules -std=c++14 %s -verify
// expected-no-diagnostics

#pragma tsuki module build A
module A {}
#pragma tsuki module contents
#pragma tsuki module begin A
template<typename T> struct A {
  friend A operator+(const A&, const A&) { return {}; }
  template<typename T2> friend void func_1(const A&, const T2 &) {}
};
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build B
module B {}
#pragma tsuki module contents
#pragma tsuki module begin B
#pragma tsuki module import A
inline void f() { A<int> a; }
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build C
module C {}
#pragma tsuki module contents
#pragma tsuki module begin C
#pragma tsuki module import A
inline void g() { A<int> a; }
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module import A
#pragma tsuki module import B
#pragma tsuki module import C

void h() {
  A<int> a;
  a + a;
  func_1(a, 0);
}
