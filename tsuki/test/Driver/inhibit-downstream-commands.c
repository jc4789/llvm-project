// RUN: not %tsuki -no-integrated-as %s 2>&1 | FileCheck %s
// CHECK: error: unknown type name 'invalid'
// CHECK-NOT: tsuki: error: assembler command failed
// CHECK-NOT: tsuki: error: linker command failed
// XFAIL: target={{.*-windows-msvc}}, target={{.*-ps5}}
invalid C code!
