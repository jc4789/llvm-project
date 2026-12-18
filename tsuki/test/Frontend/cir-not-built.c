// Test that using -emit-cir when tsuki is not built with CIR support gives a proper error message
// instead of crashing.

// This test should only run when CIR support is NOT enabled
// UNSUPPORTED: cir-support

// RUN: not %tsuki_cc1 -emit-cir %s 2>&1 | FileCheck %s
// CHECK: error: tsuki IR support not available, rebuild tsuki with -DTSUKI_ENABLE_CIR=ON

int main(void) {
  return 0;
}
