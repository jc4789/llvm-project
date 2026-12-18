// RUN: %tsuki_cc1 -fsyntax-only -fcuda-is-device -verify %s

#include "Inputs/cuda.h"

__device__ float f0(float) __attribute__((noconvergent));
__device__ __attribute__((noconvergent)) float f1(float);
[[tsuki::noconvergent]] __device__ float f2(float);

__device__ [[tsuki::noconvergent(1)]] float f3(float);
// expected-error@-1 {{'tsuki::noconvergent' attribute takes no arguments}}

__device__ [[tsuki::noconvergent]] float g0;
// expected-warning@-1 {{'tsuki::noconvergent' attribute only applies to functions and statements}}

__device__ __attribute__((convergent)) __attribute__((noconvergent)) float f4(float);
// expected-error@-1 {{'noconvergent' and 'convergent' attributes are not compatible}}
// expected-note@-2 {{conflicting attribute is here}}

__device__ [[tsuki::noconvergent]] float f5(float);
__device__ [[tsuki::convergent]] float f5(float);
// expected-error@-1 {{'tsuki::convergent' and 'tsuki::noconvergent' attributes are not compatible}}
// expected-note@-3 {{conflicting attribute is here}}

__device__ float f5(float x) {
  [[tsuki::noconvergent]] float y;
// expected-warning@-1 {{'tsuki::noconvergent' attribute only applies to functions and statements}}

  float z;

  [[tsuki::noconvergent]] z = 1;
// expected-warning@-1 {{'tsuki::noconvergent' attribute is ignored because there exists no call expression inside the statement}}

  [[tsuki::noconvergent]] z = f0(x);
}
