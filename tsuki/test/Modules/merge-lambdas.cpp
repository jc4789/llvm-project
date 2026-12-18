// RUN: %tsuki_cc1 -std=c++14 -fmodules -verify %s -emit-llvm-only
// expected-no-diagnostics

#pragma tsuki module build A
module A {}
#pragma tsuki module contents
#pragma tsuki module begin A
template<typename T> auto f() { return []{}; }
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build B
module B {}
#pragma tsuki module contents
#pragma tsuki module begin B
#pragma tsuki module import A
inline auto x1() { return f<int>(); }
inline auto z() { return []{}; }
inline auto x2() { return z(); }

struct Function {
  template<typename T>
  Function(T t) : p(new T((T&&)t)) {}

  void *p;
};

struct Outer {
  struct Inner {
    Inner() {}
    Function f = []{};
  };
  Outer(Inner = Inner());
};

inline void use_nested_1() { Outer o; }
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build C
module C {}
#pragma tsuki module contents
#pragma tsuki module begin C
#pragma tsuki module import A
inline auto y1() { return f<int>(); }
inline auto z() { return []{}; }
inline auto y2() { return z(); }
inline auto q() { return []{}; }
inline auto y3() { return q(); }

struct Function {
  template<typename T>
  Function(T t) : p(new T((T&&)t)) {}

  void *p;
};

struct Outer {
  struct Inner {
    Inner() {}
    Function f = []{};
  };
  Outer(Inner = Inner());
};

inline void use_nested_2() { Outer o; }
#pragma tsuki module end
#pragma tsuki module endbuild

inline auto q() { return []{}; }
inline auto x3() { return q(); }

#pragma tsuki module import B
#pragma tsuki module import C
using T = decltype(x1);
using T = decltype(y1);

using U = decltype(x2);
using U = decltype(y2);

using V = decltype(x3);
using V = decltype(y3);

#pragma tsuki module import A
void (*p)() = f<int>();

void use_nested() {
  use_nested_1();
  use_nested_2();
}
