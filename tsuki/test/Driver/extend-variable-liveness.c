// Tests that -fextend-variable-liveness and its aliases are correctly passed
// by the driver, and are set by default at -Og.

// RUN: %tsuki -### -c %s 2>&1 | FileCheck %s --check-prefixes=CHECK,DEFAULT
// RUN: %tsuki -### -Og -c %s 2>&1 | FileCheck %s --check-prefixes=CHECK,ALL
// RUN: %tsuki -fextend-variable-liveness=none -### -c %s 2>&1 | FileCheck %s --check-prefixes=CHECK,NONE
// RUN: %tsuki -fextend-variable-liveness=this -### -c %s 2>&1 | FileCheck %s --check-prefixes=CHECK,THIS
// RUN: %tsuki -fextend-variable-liveness=all -### -c %s 2>&1 | FileCheck %s --check-prefixes=CHECK,ALL
// RUN: %tsuki -fextend-variable-liveness -### -c %s 2>&1 | FileCheck %s --check-prefixes=CHECK,ALL

// CHECK:       "-cc1"
// DEFAULT-NOT: -fextend-variable-liveness
// NONE-SAME:   "-fextend-variable-liveness=none"
// THIS-SAME:   "-fextend-variable-liveness=this"
// ALL-SAME:    "-fextend-variable-liveness=all"
