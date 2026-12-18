// RUN: not --crash %tsuki_cc1 %s 2>&1 | FileCheck %s
// REQUIRES: crash-recovery

// Stack traces also require back traces.
// REQUIRES: backtrace

#prag\
ma tsuki __debug crash

// CHECK: prag\
// CHECK-NEXT: ma

