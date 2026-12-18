// RUN: not tsuki-tidy --invalid-arg 2>&1 | FileCheck %s

// CHECK: error: tsuki-tidy{{(\.exe)?}}: Unknown command line argument '--invalid-arg'.  Try: '{{.*}}tsuki-tidy{{(\.exe)?}} --help'
// CHECK-NEXT: tsuki-tidy{{(\.exe)?}}: Did you mean '--removed-arg'?
