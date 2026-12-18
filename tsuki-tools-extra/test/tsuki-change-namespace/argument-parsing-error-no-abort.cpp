// RUN: not tsuki-change-namespace --nonsense %s -- 2>&1 | FileCheck %s
// CHECK: tsuki-change-namespace{{(\.exe)?}}: Unknown command line argument '--nonsense'

int main() { return 0; }
