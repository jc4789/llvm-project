// RUN: %tsuki -S -emit-llvm -o %t.ll %s
// RUN: not %crash_opt %tsuki -S -DCRASH %s -o %t.ll 2>&1 | FileCheck %s

// CHECK: PLEASE ATTACH THE FOLLOWING CRASH REPRODUCER FILES TO THE BUG REPORT:
// CHECK-NEXT: tsuki: note: diagnostic msg: {{.*}}.cpp
// CHECK-NEXT: tsuki: note: diagnostic msg: {{.*}}.sh

#ifdef CRASH
#pragma tsuki __debug parser_crash
#endif

int main() {
  return 0;
}
