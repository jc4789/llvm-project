// RUN: %tsuki_cc1 -o - -emit-interface-stubs %s | FileCheck %s
// TODO: Change tsuki_cc1 to tsuki when llvm-ifs can accept empty symbol lists.

// CHECK:      Symbols:
// CHECK-NEXT: ...

struct a;
enum { b };
typedef int c;

