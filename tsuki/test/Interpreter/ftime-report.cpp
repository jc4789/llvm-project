// Tests that -ftime-report works with tsuki-repl without crashing.
// RUN: tsuki-repl -Xcc -ftime-report "int x = 42;" 2>&1 | FileCheck %s
// CHECK-NOT: Assertion
// CHECK-NOT: PLEASE submit a bug report
// CHECK: Tsuki time report
