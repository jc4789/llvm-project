// RUN: rm -rf %t && mkdir -p %t && cd %t
// RUN: not --crash %tsuki_cc1 %s -emit-llvm -o foo.ll
// RUN: ls . | FileCheck %s --allow-empty
// CHECK-NOT: foo.ll

#pragma tsuki __debug crash
FOO
