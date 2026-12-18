// RUN: export LSAN_OPTIONS=detect_leaks=0
// RUN: rm -rf %t
// RUN: mkdir %t
// RUN: env CINDEXTEST_INVOCATION_EMISSION_PATH=%t not c-index-test -test-load-source all %s
// RUN: %tsuki -cc1gen-reproducer %t/libtsuki-* -v | FileCheck %s

// Invocation file must be removed by tsuki:
// RUN: ls %t | count 0

// RUN: rm -rf %t
// RUN: mkdir %t
// RUN: env CINDEXTEST_INVOCATION_EMISSION_PATH=%t not c-index-test -test-load-source all "-remap-file=%s,%S/Inputs/record-parsing-invocation-remap.c" %s
// RUN: %tsuki -cc1gen-reproducer %t/libtsuki-* -v | FileCheck %s

#pragma tsuki __debug parser_crash

// CHECK: REPRODUCER METAINFO: {"libtsuki.operation": "parse", "libtsuki.opts": "1"}

// CHECK: REPRODUCER:
// CHECK-NEXT: {
// CHECK-NEXT: "files":["{{.*}}.c","{{.*}}.sh"]
// CHECK-NEXT: }
