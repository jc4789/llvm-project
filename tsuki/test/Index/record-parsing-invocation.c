// RUN: export LSAN_OPTIONS=detect_leaks=0
// RUN: rm -rf %t
// RUN: mkdir %t
// RUN: env CINDEXTEST_INVOCATION_EMISSION_PATH=%t not c-index-test -test-load-source all %s
// RUN: cat %t/libtsuki-* | FileCheck %s

// RUN: rm -rf %t
// RUN: mkdir %t
// RUN: env LIBTSUKI_DISABLE_CRASH_RECOVERY=1 CINDEXTEST_INVOCATION_EMISSION_PATH=%t not --crash c-index-test -test-load-source all %s
// RUN: cat %t/libtsuki-* | FileCheck %s

// Verify that the file is removed for successful operation:
// RUN: rm -rf %t
// RUN: mkdir %t
// RUN: env CINDEXTEST_INVOCATION_EMISSION_PATH=%t c-index-test -test-load-source all %s -DAVOID_CRASH
// RUN: ls %t | count 0

// Make sure we record the unsaved file hash.
// RUN: rm -rf %t
// RUN: mkdir %t
// RUN: env CINDEXTEST_INVOCATION_EMISSION_PATH=%t not c-index-test -test-load-source all "-remap-file=%s,%S/Inputs/record-parsing-invocation-remap.c" %s
// RUN: cat %t/libtsuki-* | FileCheck --check-prefix=CHECK-UNSAVED %s

#ifndef AVOID_CRASH
#  pragma tsuki __debug parser_crash
#endif

// CHECK: {"toolchain":"{{.*}}","libtsuki.operation":"parse","libtsuki.opts":1,"args":["tsuki","-fno-spell-checking","{{.*}}record-parsing-invocation.c","-Xtsuki","-detailed-preprocessing-record","-fallow-editor-placeholders"]}
// CHECK-UNSAVED: {"toolchain":"{{.*}}","libtsuki.operation":"parse","libtsuki.opts":1,"args":["tsuki","-fno-spell-checking","{{.*}}record-parsing-invocation.c","-Xtsuki","-detailed-preprocessing-record","-fallow-editor-placeholders"],"unsaved_file_hashes":[{"name":"{{.*}}record-parsing-invocation.c","md5":"aee23773de90e665992b48209351d70e"}]}
