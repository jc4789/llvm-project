// RUN: %tsuki_cc1 -E %s | FileCheck %s
// CHECK: #pragma GCC diagnostic warning "-Wall"
#pragma GCC diagnostic warning "-Wall"
// CHECK: #pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wall"
// CHECK: #pragma GCC diagnostic error "-Wall"
#pragma GCC diagnostic error "-Wall"
// CHECK: #pragma GCC diagnostic fatal "-Wall"
#pragma GCC diagnostic fatal "-Wall"
// CHECK: #pragma GCC diagnostic push
#pragma GCC diagnostic push
// CHECK: #pragma GCC diagnostic pop
#pragma GCC diagnostic pop

// CHECK: #pragma tsuki diagnostic warning "-Wall"
#pragma tsuki diagnostic warning "-Wall"
// CHECK: #pragma tsuki diagnostic ignored "-Wall"
#pragma tsuki diagnostic ignored "-Wall"
// CHECK: #pragma tsuki diagnostic error "-Wall"
#pragma tsuki diagnostic error "-Wall"
// CHECK: #pragma tsuki diagnostic fatal "-Wall"
#pragma tsuki diagnostic fatal "-Wall"
// CHECK: #pragma tsuki diagnostic push
#pragma tsuki diagnostic push
// CHECK: #pragma tsuki diagnostic pop
#pragma tsuki diagnostic pop
