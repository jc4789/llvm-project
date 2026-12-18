// RUN: %tsuki_cc1 -std=c++11 -triple x86_64-linux-gnu -fmodules -emit-llvm %s -o - | FileCheck %s
// RUN: %tsuki_cc1 -std=c++11 -triple x86_64-apple-macos -fmodules -emit-llvm %s -o - | FileCheck %s
#pragma tsuki module build A
module A {}
#pragma tsuki module contents
#pragma tsuki module begin A
__attribute__((target("default"))) void f();
__attribute__((target("sse4.2"))) void f();
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build B
module B {}
#pragma tsuki module contents
#pragma tsuki module begin B
__attribute__((target("default"))) void f();
__attribute__((target("sse4.2"))) void f();
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module import A
#pragma tsuki module import B
void g() { f(); }

// Negative tests to validate that the resolver only calls each 1x.
// CHECK: define weak_odr ptr @_Z1fv.resolver
// CHECK: ret ptr @_Z1fv.sse4.2
// CHECK-NOT: ret ptr @_Z1fv.sse4.2
// CHECK: ret ptr @_Z1fv
// CHECK-NOT: ret ptr @_Z1fv
