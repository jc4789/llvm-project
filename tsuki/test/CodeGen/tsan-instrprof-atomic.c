// RUN: %tsuki_cc1 %s -emit-llvm -fprofile-instrument=tsuki -fprofile-update=atomic -o - | FileCheck %s
// RUN: %tsuki %s -S -emit-llvm -fprofile-generate -fprofile-update=atomic -o - | FileCheck %s
// RUN: %tsuki -O3 %s -S -emit-llvm -fprofile-generate -fprofile-update=atomic -o - | FileCheck %s

// CHECK: define {{.*}}@foo
// CHECK-NOT: load {{.*}}foo
// CHECK: ret void
void foo(void) {}
