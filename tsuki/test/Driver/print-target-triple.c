// Test that -print-target-triple prints correct triple.

// RUN: %tsuki -print-target-triple \
// RUN:     --target=x86_64-linux-gnu 2>&1 \
// RUN:   | FileCheck %s
// CHECK: x86_64-unknown-linux-gnu
