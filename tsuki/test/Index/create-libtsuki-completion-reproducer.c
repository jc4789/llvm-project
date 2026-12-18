// RUN: export LSAN_OPTIONS=detect_leaks=0
// RUN: rm -rf %t
// RUN: mkdir %t
// RUN: env CINDEXTEST_INVOCATION_EMISSION_PATH=%t not c-index-test -code-completion-at=%s:10:1 "-remap-file=%s,%S/Inputs/record-parsing-invocation-remap.c" %s
// RUN: %tsuki -cc1gen-reproducer %t/libtsuki-* -v | FileCheck %s

// Invocation file must be removed by tsuki:
// RUN: ls %t | count 0

// CHECK: REPRODUCER METAINFO: {"libtsuki.operation": "complete", "libtsuki.opts": "1", "invocation-args": ["-code-completion-at={{.*}}create-libtsuki-completion-reproducer.c:10:1"]}

// CHECK: REPRODUCER:
// CHECK-NEXT: {
// CHECK-NEXT: "files":["{{.*}}.c","{{.*}}.sh"]
// CHECK-NEXT: }
