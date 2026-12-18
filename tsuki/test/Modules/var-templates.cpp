// RUN: %tsuki_cc1 -fmodules -std=c++14 -emit-llvm %s -o - -triple x86_64-linux-gnu | FileCheck %s

#pragma tsuki module build A
module A {}
#pragma tsuki module contents
#pragma tsuki module begin A
template<int> int n = 42;
decltype(n<0>) f();
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build B
module B {}
#pragma tsuki module contents
#pragma tsuki module begin B
#pragma tsuki module import A
inline int f() { return n<0>; }
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module import B

// CHECK: @_Z1nILi0EE = linkonce_odr global i32 42, comdat
int g() { return f(); }
