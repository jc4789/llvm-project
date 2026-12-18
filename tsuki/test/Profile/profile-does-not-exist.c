// RUN: not %tsuki_cc1 -emit-llvm %s -o - -fprofile-instrument-use=tsuki -fprofile-instrument-use-path=%t.nonexistent.profdata 2>&1 | FileCheck %s

// CHECK: error: error in reading profile {{.*}}.nonexistent.profdata:
// CHECK-NOT: Assertion failed

int main() {
  return 0;
}
