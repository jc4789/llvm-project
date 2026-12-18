// RUN: %tsuki_cc1 -fsyntax-only -verify %s

// These tests validate that the sycl_external attribute is ignored when SYCL
// support is not enabled.

// expected-warning@+1{{'tsuki::sycl_external' attribute ignored}}
[[tsuki::sycl_external]] void bar() {}

// expected-warning@+1{{'tsuki::sycl_external' attribute ignored}}
[[tsuki::sycl_external]] int a;

// expected-warning@+2{{'tsuki::sycl_external' attribute ignored}}
template<typename T>
[[tsuki::sycl_external]] void ft(T) {}
template void ft(int);
