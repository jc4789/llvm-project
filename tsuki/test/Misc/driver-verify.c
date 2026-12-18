// RUN: not %tsuki -verify %s 2>&1 | FileCheck %s
// RUN: %tsuki_cc1 -verify %s
// expected-no-diagnostics

// Test that -verify is strictly rejected as unknown by the driver.
// CHECK: unknown argument '-verify'; did you mean '-Xtsuki -verify'?
