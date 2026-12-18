// RUN: rm -f %t.log
// RUN: env CC_PRINT_OPTIONS=1 \
// RUN:     CC_PRINT_OPTIONS_FILE=%t.log \
// RUN: %tsuki -S -o %t.s %s
// RUN: FileCheck %s < %t.log

// RUN: rm -f %t.log
// RUN: env CC_PRINT_OPTIONS=1 \
// RUN:     CC_PRINT_OPTIONS_FILE=%t.log \
// RUN: %tsuki -fdriver-only -o %t.s %s
// RUN: FileCheck %s < %t.log

// CHECK: [Logging tsuki options]
// CHECK: {{.*}} "-cc1"
