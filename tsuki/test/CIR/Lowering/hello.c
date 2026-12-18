// Smoke test for TsukiIR-to-LLVM IR code generation
// RUN: %tsuki_cc1 -triple x86_64-unknown-linux-gnu -ftsukiir -emit-llvm %s -o %t-cir.ll
// RUN: FileCheck %s --input-file %t-cir.ll
// RUN: %tsuki_cc1 -triple x86_64-unknown-linux-gnu -emit-llvm %s -o %t.ll
// RUN: FileCheck %s -check-prefix=OGCG --input-file %t.ll

int b = 2;

// CHECK: @b = global i32 2, align 4
// OGCG:  @b = global i32 2, align 4

int a;

// CHECK: @a = global i32 0, align 4
// OGCG:  @a = global i32 0, align 4
