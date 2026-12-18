// Test this without pch.
// RUN: %tsuki_cc1 %s -include %s -verify -fsyntax-only

// Test with pch.
// RUN: %tsuki_cc1 %s -emit-pch -o %t
// RUN: %tsuki_cc1 %s -include-pch %t -verify -fsyntax-only

// expected-no-diagnostics

#ifndef HEADER
#define HEADER

#pragma tsuki diagnostic ignored "-Wtautological-compare"

#else

void f(void) {
  int a = 0;
  int b = a==a;
}

#endif
