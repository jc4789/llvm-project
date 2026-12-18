// Test that -print-target-triple prints correct triple.

// RUN: %tsuki -print-effective-triple \
// RUN:     --target=thumb-linux-gnu 2>&1 \
// RUN:   | FileCheck %s
// CHECK: armv4t-unknown-linux-gnu
