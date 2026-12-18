// RUN: not tsuki-include-fixer --nonsense %s -- 2>&1 | FileCheck %s
// CHECK: tsuki-include-fixer{{(\.exe)?}}: Unknown command line argument '--nonsense'

int main() { return 0; }
