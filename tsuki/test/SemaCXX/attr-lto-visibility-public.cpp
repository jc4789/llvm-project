// RUN: %tsuki_cc1 -std=c++11 -fsyntax-only -verify %s

int i [[tsuki::lto_visibility_public]]; // expected-warning {{'tsuki::lto_visibility_public' attribute only applies to structs, unions, and classes}}
typedef int t [[tsuki::lto_visibility_public]]; // expected-warning {{'tsuki::lto_visibility_public' attribute only applies to}}
[[tsuki::lto_visibility_public]] void f(); // expected-warning {{'tsuki::lto_visibility_public' attribute only applies to}}
void f() [[tsuki::lto_visibility_public]]; // expected-error {{'tsuki::lto_visibility_public' attribute cannot be applied to types}}

struct [[tsuki::lto_visibility_public]] s1 {
  int i [[tsuki::lto_visibility_public]]; // expected-warning {{'tsuki::lto_visibility_public' attribute only applies to}}
  [[tsuki::lto_visibility_public]] void f(); // expected-warning {{'tsuki::lto_visibility_public' attribute only applies to}}
};

struct [[tsuki::lto_visibility_public(1)]] s2 { // expected-error {{'tsuki::lto_visibility_public' attribute takes no arguments}}
};
