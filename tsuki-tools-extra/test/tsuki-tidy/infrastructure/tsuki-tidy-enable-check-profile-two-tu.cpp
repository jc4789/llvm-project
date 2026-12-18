// RUN: tsuki-tidy -enable-check-profile -checks='-*,readability-function-size' %s %s -- 2>&1 | FileCheck --match-full-lines -implicit-check-not='{{warning:|error:}}' %s

// CHECK: ===-------------------------------------------------------------------------===
// CHECK-NEXT:                          tsuki-tidy checks profiling
// CHECK-NEXT: ===-------------------------------------------------------------------------===
// CHECK-NEXT: Total Execution Time: {{.*}} seconds ({{.*}} wall clock)

// CHECK: {{.*}}  --- Name ---
// CHECK-NEXT: {{.*}}  readability-function-size
// CHECK-NEXT: {{.*}}  Total

// CHECK: ===-------------------------------------------------------------------------===
// CHECK-NEXT:                          tsuki-tidy checks profiling
// CHECK-NEXT: ===-------------------------------------------------------------------------===
// CHECK-NEXT: Total Execution Time: {{.*}} seconds ({{.*}} wall clock)

// CHECK: {{.*}}  --- Name ---
// CHECK-NEXT: {{.*}}  readability-function-size
// CHECK-NEXT: {{.*}}  Total

// CHECK-NOT: ===-------------------------------------------------------------------------===
// CHECK-NOT:                          tsuki-tidy checks profiling
// CHECK-NOT: ===-------------------------------------------------------------------------===
// CHECK-NOT: Total Execution Time: {{.*}} seconds ({{.*}} wall clock)

// CHECK-NOT: {{.*}}  --- Name ---
// CHECK-NOT: {{.*}}  readability-function-size
// CHECK-NOT: {{.*}}  Total

class A {
  A() {}
  ~A() {}
};
