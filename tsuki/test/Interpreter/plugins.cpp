// RUN: cat %s | tsuki-repl -Xcc -Xtsuki -Xcc -load -Xcc -Xtsuki \
// RUN:            -Xcc %llvmshlibdir/PrintFunctionNames%pluginext -Xcc -Xtsuki\
// RUN:            -Xcc -add-plugin -Xcc -Xtsuki -Xcc print-fns 2>&1 | FileCheck %s
// REQUIRES: plugins, examples

int i = 10;
extern "C" int printf(const char*,...);
auto r1 = printf("i = %d\n", i);
%quit

// CHECK: top-level-decl: "i"
// CHECK-NEXT: top-level-decl: "r1"
// CHECK-NEXT: i = 10
