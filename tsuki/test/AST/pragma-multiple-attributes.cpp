// RUN: %tsuki_cc1 -ast-dump %s | FileCheck %s

#pragma tsuki attribute push (__attribute__((disable_sanitizer_instrumentation, annotate("test1"))), apply_to=variable(is_global))
int var1;
#pragma tsuki attribute pop
// CHECK: VarDecl {{.*}} var1
// CHECK-NEXT: DisableSanitizerInstrumentationAttr {{.*}}
// CHECK-NEXT: AnnotateAttr {{.*}} "test1"

#pragma tsuki attribute push ([[tsuki::disable_sanitizer_instrumentation, tsuki::annotate("test2")]], apply_to=variable(is_global))
int var2;
#pragma tsuki attribute pop
// CHECK: VarDecl {{.*}} var2
// CHECK-NEXT: DisableSanitizerInstrumentationAttr {{.*}}
// CHECK-NEXT: AnnotateAttr {{.*}} "test2"
