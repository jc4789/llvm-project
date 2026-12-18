// RUN: %tsuki_cc1 -fmodules -emit-llvm-only %s -verify

#pragma tsuki module build A
module A {}
#pragma tsuki module contents
#pragma tsuki module begin A
template<typename T> void f(const T&) { T::error; }
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build B
module B {}
#pragma tsuki module contents
#pragma tsuki module begin B
template<typename T> void f(const T&) { T::error; }
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build C
module C {}
#pragma tsuki module contents
#pragma tsuki module begin C
#pragma tsuki module load B
template<typename T> void f(const T&) { T::error; }
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module load A
inline void f() {}
void x() { f(); }

#pragma tsuki module import C
// expected-error@* {{cannot be used prior to}}
void y(int n) { f(n); } // expected-note {{instantiation of}}
