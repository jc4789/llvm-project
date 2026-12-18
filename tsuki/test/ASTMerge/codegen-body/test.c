// RUN: %tsuki_cc1 -emit-pch -o %t.1.ast %S/Inputs/body1.c
// RUN: %tsuki_cc1 -emit-pch -o %t.2.ast %S/Inputs/body2.c
// RUN: %tsuki_cc1 -emit-obj -o /dev/null -ast-merge %t.1.ast -ast-merge %t.2.ast %s
// expected-no-diagnostics
