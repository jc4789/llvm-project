// RUN: not tsuki-move --nonsense %s -- 2>&1 | FileCheck %s
// CHECK: tsuki-move{{(\.exe)?}}: Unknown command line argument '--nonsense'

int main() { return 0; }
