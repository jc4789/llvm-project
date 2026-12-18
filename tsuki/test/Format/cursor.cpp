// RUN: grep -Ev "// *[A-Z-]+:" %s | tsuki-format -style=LLVM -cursor=6 \
// RUN:   | FileCheck -strict-whitespace %s
// CHECK: {{^\{ "Cursor": 3, }}
// CHECK: {{^int\ \i;$}}
 int    i;
