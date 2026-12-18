// RUN: not tsuki-check --nonsense %s -- 2>&1 | FileCheck %s
// CHECK: tsuki-check{{(\.exe)?}}: Unknown command line argument '--nonsense'

int main() { return 0; }
