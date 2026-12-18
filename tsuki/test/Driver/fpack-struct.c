// RUN: %tsuki -fpack-struct -### %s 2> %t
// RUN: FileCheck < %t %s
// RUN: %tsuki -fpack-struct=8 -### %s 2> %t
// RUN: FileCheck < %t %s --check-prefix=CHECK-EQ

// CHECK: "-cc1"
// CHECK: "-fpack-struct=1"

// CHECK-EQ: "-cc1"
// CHECK-EQ: "-fpack-struct=8"
