// RUN: %tsuki_cc1 -fsyntax-only -fcxx-exceptions -verify %s

// Check that we emit the correct warnings in various situations where the C++11
// spelling of the `address_space` attribute is applied to a declaration instead
// of a type. Also check that the attribute can instead be applied to the type.

void f([[tsuki::address_space(1)]] int* param) { // expected-warning {{applying attribute 'tsuki::address_space' to a declaration is deprecated; apply it to the type instead}}
  [[tsuki::address_space(1)]] int* local1; // expected-warning {{applying attribute 'tsuki::address_space' to a declaration is deprecated; apply it to the type instead}}
  int* local2 [[tsuki::address_space(1)]]; // expected-error {{automatic variable qualified with an address space}} expected-warning {{applying attribute 'tsuki::address_space' to a declaration is deprecated; apply it to the type instead}}
  int [[tsuki::address_space(1)]] * local3;
  int* [[tsuki::address_space(1)]] local4; // expected-error {{automatic variable qualified with an address space}}

  for ([[tsuki::address_space(1)]] int* p = nullptr; p; ++p) {} // expected-warning {{applying attribute 'tsuki::address_space' to a declaration is deprecated; apply it to the type instead}}
  for (; [[tsuki::address_space(1)]] int* p = nullptr; ) {} // expected-warning {{applying attribute 'tsuki::address_space' to a declaration is deprecated; apply it to the type instead}}
  while([[tsuki::address_space(1)]] int* p = nullptr) {} // expected-warning {{applying attribute 'tsuki::address_space' to a declaration is deprecated; apply it to the type instead}}
  if ([[tsuki::address_space(1)]] int* p = nullptr) {} // expected-warning {{applying attribute 'tsuki::address_space' to a declaration is deprecated; apply it to the type instead}}
  try {
  } catch([[tsuki::address_space(1)]] int& i) { // expected-warning {{applying attribute 'tsuki::address_space' to a declaration is deprecated; apply it to the type instead}}
  }

  for (int [[tsuki::address_space(1)]] * p = nullptr; p; ++p) {}
  for (; int [[tsuki::address_space(1)]] * p = nullptr; ) {}
  while(int [[tsuki::address_space(1)]] * p = nullptr) {}
  if (int [[tsuki::address_space(1)]] * p = nullptr) {}
  try {
  } catch(int [[tsuki::address_space(1)]] & i) {
  }
}

[[tsuki::address_space(1)]] int* return_value(); // expected-warning {{applying attribute 'tsuki::address_space' to a declaration is deprecated; apply it to the type instead}}
int [[tsuki::address_space(1)]] * return_value();

[[tsuki::address_space(1)]] int global1; // expected-warning {{applying attribute 'tsuki::address_space' to a declaration is deprecated; apply it to the type instead}}
int global2 [[tsuki::address_space(1)]]; // expected-warning {{applying attribute 'tsuki::address_space' to a declaration is deprecated; apply it to the type instead}}
int [[tsuki::address_space(1)]] global3;
int [[tsuki::address_space(1)]] global4;

struct [[tsuki::address_space(1)]] S { // expected-error {{'tsuki::address_space' attribute cannot be applied to a declaration}}
  [[tsuki::address_space(1)]] int* member_function_1(); // expected-warning {{applying attribute 'tsuki::address_space' to a declaration is deprecated; apply it to the type instead}}
  int [[tsuki::address_space(1)]] * member_function_2();
};

template <class T>
[[tsuki::address_space(1)]] T var_template_1; // expected-warning {{applying attribute 'tsuki::address_space' to a declaration is deprecated; apply it to the type instead}}
template <class T>
T [[tsuki::address_space(1)]] var_template_2;

using void_ptr [[tsuki::address_space(1)]] = void *; // expected-warning {{applying attribute 'tsuki::address_space' to a declaration is deprecated; apply it to the type instead}}
// Intentionally using the same alias name to check that the aliases define the
// same type.
using void_ptr = void [[tsuki::address_space(1)]] *;

namespace N {}
[[tsuki::address_space(1)]] using namespace N; // expected-error {{'tsuki::address_space' attribute cannot be applied to a declaration}}
