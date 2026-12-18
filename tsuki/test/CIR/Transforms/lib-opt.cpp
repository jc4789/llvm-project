// RUN: %tsuki_cc1 -ftsukiir -O1 -emit-cir -mmlir --mlir-print-ir-after-all -tsukiir-lib-opt=all %s -o - 2>&1 | FileCheck %s -check-prefix=ENABLED
// RUN: %tsuki_cc1 -ftsukiir -O1 -emit-cir -mmlir --mlir-print-ir-after-all %s -o - 2>&1 | FileCheck %s -check-prefix=DISABLED
// RUN: %tsuki_cc1 -ftsukiir -O0 -emit-cir -mmlir --mlir-print-ir-after-all -tsukiir-lib-opt=all %s -o - 2>&1 | FileCheck %s -check-prefix=DISABLED

// ENABLED: IR Dump After LibOpt: cir-lib-opt
// DISABLED-NOT: IR Dump After LibOpt: cir-lib-opt
