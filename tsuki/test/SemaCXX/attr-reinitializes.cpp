// RUN: %tsuki_cc1 -fsyntax-only -verify -std=c++11 %s

[[tsuki::reinitializes]] int a; // expected-error {{'tsuki::reinitializes' attribute only applies to non-static non-const member functions}}

[[tsuki::reinitializes]] void f(); // expected-error {{only applies to}}

struct A {
  [[tsuki::reinitializes]] void foo();
  __attribute__((reinitializes)) void gnu_foo();
  [[tsuki::reinitializes]] void bar() const; // expected-error {{only applies to}}
  [[tsuki::reinitializes]] static void baz(); // expected-error {{only applies to}}
  [[tsuki::reinitializes]] int a; // expected-error {{only applies to}}

  [[tsuki::reinitializes("arg")]] void qux(); // expected-error {{'tsuki::reinitializes' attribute takes no arguments}}
};
