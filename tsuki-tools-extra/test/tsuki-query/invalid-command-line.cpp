// RUN: not tsuki-query --invalid-arg 2>&1 | FileCheck %s

// CHECK: error: tsuki-query{{(\.exe)?}}: Unknown command line argument '--invalid-arg'.  Try: '{{.*}}tsuki-query{{(\.exe)?}} --help'
// CHECK-NEXT: tsuki-query{{(\.exe)?}}: Did you mean '--extra-arg'?
