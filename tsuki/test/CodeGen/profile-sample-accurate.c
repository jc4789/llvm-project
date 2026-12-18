// Test to ensure -emit-llvm profile-sample-accurate is honored by tsuki.
// RUN: %tsuki -S -emit-llvm %s -fprofile-sample-accurate -o - | FileCheck %s

// CHECK: define{{.*}} void @foo()
// CHECK: attributes{{.*}} "profile-sample-accurate"
void foo(void) {
}
