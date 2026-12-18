// RUN: %tsuki_cc1 -fsyntax-only -verify -ffreestanding %s
// RUN: %tsuki_cc1 -fsyntax-only -verify -ffreestanding %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

typedef __UINTPTR_TYPE__ uintptr_t;

char *a = (void*)(uintptr_t)(void*)&a;
