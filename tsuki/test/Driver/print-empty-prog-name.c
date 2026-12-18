// Test that -print-prog-name= correctly returns an empty string

// RUN: %tsuki -print-prog-name= 2>&1 | FileCheck %s
// CHECK-NOT:{{.+}}

