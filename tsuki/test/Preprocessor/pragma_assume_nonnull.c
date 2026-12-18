// RUN: %tsuki_cc1 -fsyntax-only -verify %s
// RUN: %tsuki_cc1 -E %s | FileCheck %s

// CHECK: #pragma tsuki assume_nonnull begin
#pragma tsuki assume_nonnull begin

int bar(int * ip) { return *ip; }

// CHECK: #pragma tsuki assume_nonnull end
#pragma tsuki assume_nonnull end

int foo(int * _Nonnull ip) { return *ip; }

int main(void) {
   return bar(0) + foo(0); // expected-warning 2 {{null passed to a callee that requires a non-null argument}}
}
