// RUN: %tsuki %s -emit-llvm -S -o - | FileCheck %s
// Verify that tsuki version appears in the llvm.ident metadata.

// CHECK: !llvm.ident = !{{{.*}}}
// CHECK: !{{[0-9]+}} = !{!{{.*}}

