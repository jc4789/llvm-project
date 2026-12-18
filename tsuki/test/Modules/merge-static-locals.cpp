// RUN: %tsuki_cc1 -std=c++17 -fmodules -verify %s
// expected-no-diagnostics

#pragma tsuki module build A
module A {}
#pragma tsuki module contents
#pragma tsuki module begin A
template<int*> struct X {};
auto get() { static int n; return X<&n>(); }
using A = decltype(get());
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build B
module B {}
#pragma tsuki module contents
#pragma tsuki module begin B
template<int*> struct X {};
auto get() { static int n; return X<&n>(); }
using B = decltype(get());
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module import A
#pragma tsuki module import B
using T = A;
using T = B;
