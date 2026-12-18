// RUN: %tsuki_cc1 -std=c++20 -triple x86_64-unknown-linux-gnu -ftsukiir -emit-cir %s -o %t.cir
// RUN: FileCheck --input-file=%t.cir %s --check-prefix=CHECK-O0
// RUN: %tsuki_cc1 -std=c++20 -triple x86_64-unknown-linux-gnu -O1 -ftsukiir -emit-cir %s -o %t.cir
// RUN: FileCheck --input-file=%t.cir %s --check-prefix=CHECK-O1
// RUN: %tsuki_cc1 -std=c++20 -triple x86_64-unknown-linux-gnu -O2 -ftsukiir -emit-cir %s -o %t.cir
// RUN: FileCheck --input-file=%t.cir %s --check-prefix=CHECK-O2
// RUN: %tsuki_cc1 -std=c++20 -triple x86_64-unknown-linux-gnu -O3 -ftsukiir -emit-cir %s -o %t.cir
// RUN: FileCheck --input-file=%t.cir %s --check-prefix=CHECK-O3
// RUN: %tsuki_cc1 -std=c++20 -triple x86_64-unknown-linux-gnu -Os -ftsukiir -emit-cir %s -o %t.cir
// RUN: FileCheck --input-file=%t.cir %s --check-prefix=CHECK-Os
// RUN: %tsuki_cc1 -std=c++20 -triple x86_64-unknown-linux-gnu -Oz -ftsukiir -emit-cir %s -o %t.cir
// RUN: FileCheck --input-file=%t.cir %s --check-prefix=CHECK-Oz

void f() {}

// CHECK-O0: module{{.*}} attributes
// CHECK-O0-NOT: cir.opt_info
// CHECK-O1: module{{.*}} attributes {{.+}}cir.opt_info = #cir.opt_info<level = 1, size = 0>{{.+}}
// CHECK-O2: module{{.*}} attributes {{.+}}cir.opt_info = #cir.opt_info<level = 2, size = 0>{{.+}}
// CHECK-O3: module{{.*}} attributes {{.+}}cir.opt_info = #cir.opt_info<level = 3, size = 0>{{.+}}
// CHECK-Os: module{{.*}} attributes {{.+}}cir.opt_info = #cir.opt_info<level = 2, size = 1>{{.+}}
// CHECK-Oz: module{{.*}} attributes {{.+}}cir.opt_info = #cir.opt_info<level = 2, size = 2>{{.+}}
