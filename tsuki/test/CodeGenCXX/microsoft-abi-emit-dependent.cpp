// RUN: %tsuki_cc1 -emit-llvm-only -fmodules -triple x86_64-windows %s
// PR36181
#pragma tsuki module build foo
module foo {}
#pragma tsuki module contents
template <typename T> struct A {
  friend void f(A<T>) {}
};
#pragma tsuki module endbuild
#pragma tsuki module import foo
void g() { f(A<int>()); }
