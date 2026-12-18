// RUN: not tsuki-reorder-fields --nonsense %s -- 2>&1 | FileCheck %s
// CHECK: tsuki-reorder-fields{{(\.exe)?}}: Unknown command line argument '--nonsense'

int main() { return 0; }
