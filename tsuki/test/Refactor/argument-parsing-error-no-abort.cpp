// RUN: not tsuki-refactor --nonsense 2>&1 | FileCheck %s
// CHECK: tsuki-refactor{{(\.exe)?}}: Unknown command line argument '--nonsense'
