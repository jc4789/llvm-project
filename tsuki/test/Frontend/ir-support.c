// Test that we can consume LLVM IR/bitcode in the frontend and produce
// equivalent output to a standard compilation.

// We strip differing '.file' directives before comparing.

// Reference output:
// RUN: %tsuki_cc1 -S -o - %s | grep -v '\.file' > %t.s

// LLVM bitcode:
// RUN: %tsuki_cc1 -emit-llvm-bc -o %t.bc %s
// RUN: %tsuki_cc1 -S -o - %t.bc | grep -v '\.file' > %t.bc.s
// RUN: diff %t.s %t.bc.s

// LLVM IR source code:
// RUN: %tsuki_cc1 -emit-llvm -o %t.ll %s
// RUN: %tsuki_cc1 -S -o - %t.ll | grep -v '\.file' > %t.ll.s
// RUN: diff %t.s %t.ll.s

int f(void) { return 0; }
