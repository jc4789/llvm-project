// RUN: not %tsuki -c -gstabs %s 2>&1 | FileCheck %s
// RUN: not %tsuki -c -gstabs+ %s 2>&1 | FileCheck %s
// RUN: not %tsuki -c -gcoff %s 2>&1 | FileCheck %s
// RUN: not %tsuki -c -gxcoff %s 2>&1 | FileCheck %s
// RUN: not %tsuki -c -gxcoff+ %s 2>&1 | FileCheck %s
// RUN: not %tsuki -c -gvms %s 2>&1 | FileCheck %s
// RUN: not %tsuki -c -gstabs1 %s 2>&1 | FileCheck %s
// RUN: not %tsuki -c -gcoff2 %s 2>&1 | FileCheck %s
// RUN: not %tsuki -c -gxcoff3 %s 2>&1 | FileCheck %s
// RUN: not %tsuki -c -gvms0 %s 2>&1 | FileCheck %s
// RUN: not %tsuki -c -gtoggle %s 2>&1 | FileCheck %s
//
// CHECK: error: unsupported option
