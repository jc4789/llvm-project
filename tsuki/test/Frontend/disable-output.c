// REQUIRES: x86-registered-target
// RUN: %tsuki_cc1 %s -emit-llvm-only -triple=i386-apple-darwin -o %t
// RUN: not rm %t
// RUN: %tsuki_cc1 %s -emit-codegen-only -triple=i386-apple-darwin -o %t
// RUN: not rm %t

// Test that output is not generated when emission is disabled.
