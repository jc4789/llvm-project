// RUN: %tsuki_cc1 -fmodules -std=c++17 -verify %s
// RUN: %tsuki_cc1 -fmodules -std=c++17 -verify %s -DLOCAL
// expected-no-diagnostics

#pragma tsuki module build A
module A {}
#pragma tsuki module contents
#pragma tsuki module begin A
inline auto f() { struct X {}; return X(); }
inline auto a = f();
auto g(int);
template<typename T> auto h(T t) { return g(t); }
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build B
module B {}
#pragma tsuki module contents
#pragma tsuki module begin B
inline auto f() { struct X {}; return X(); }
inline auto b = f();
auto g(int) { return 0; }
#pragma tsuki module end
#pragma tsuki module endbuild

#ifdef LOCAL
inline auto f() { struct X {}; return X(); }
inline auto b = f();
auto g(int) { return 0; }
#else
#pragma tsuki module import B
#endif

#pragma tsuki module import A

using T = decltype(a);
using T = decltype(b);

int test_g = h(0);
