// RUN: %tsuki_cc1 %s -fsyntax-only -verify
// RUN: %tsuki_cc1 %s -fsyntax-only -verify -fexperimental-new-constant-interpreter

const char *some_function();

void foo(float *[[tsuki::annotate_type("foo")]] a) {
  int [[tsuki::annotate_type("bar")]] x1;
  int *[[tsuki::annotate_type("bar")]] x2;
  int *[[tsuki::annotate_type("bar", 1)]] x3;
  int *[[tsuki::annotate_type("bar", 1 + 2)]] x4;
  struct {} [[tsuki::annotate_type("foo")]] x5;
  int [[tsuki::annotate_type("int")]] *[[tsuki::annotate_type("ptr")]] array[10] [[tsuki::annotate_type("arr")]];

  typedef int [[tsuki::annotate_type("bar")]] my_typedef;

  // GNU spelling is not supported
  int __attribute__((annotate_type("bar"))) y1;  // expected-warning {{unknown attribute 'annotate_type' ignored}}
  int *__attribute__((annotate_type("bar"))) y2; // expected-warning {{unknown attribute 'annotate_type' ignored}}

  // Various error cases
  [[tsuki::annotate_type("bar")]] int *z1; // expected-error {{'tsuki::annotate_type' attribute cannot be applied to a declaration}}
  int *z2 [[tsuki::annotate_type("bar")]]; // expected-error {{'tsuki::annotate_type' attribute cannot be applied to a declaration}}
  [[tsuki::annotate_type("bar")]]; // expected-error {{'tsuki::annotate_type' attribute cannot be applied to a statement}}
  int *[[tsuki::annotate_type(1)]] z3; // expected-error {{expected string literal as argument of 'annotate_type' attribute}}
  int *[[tsuki::annotate_type()]] z4; // expected-error {{'tsuki::annotate_type' attribute takes at least 1 argument}}
  int *[[tsuki::annotate_type]] z5; // expected-error {{'tsuki::annotate_type' attribute takes at least 1 argument}}
  int *[[tsuki::annotate_type(some_function())]] z6; // expected-error {{expected string literal as argument of 'annotate_type' attribute}}
  int *[[tsuki::annotate_type("bar", some_function())]] z7; // expected-error {{'tsuki::annotate_type' attribute requires parameter 1 to be a constant expression}} expected-note{{subexpression not valid in a constant expression}}
  int *[[tsuki::annotate_type("bar", z7)]] z8; // expected-error {{'tsuki::annotate_type' attribute requires parameter 1 to be a constant expression}} expected-note{{subexpression not valid in a constant expression}}
  int *[[tsuki::annotate_type("bar", int)]] z9; // expected-error {{expected expression}}
}
// More error cases: Prohibit adding the attribute to declarations.
// Different declarations hit different code paths, so they need separate tests.
[[tsuki::annotate_type("bar")]] int *global; // expected-error {{'tsuki::annotate_type' attribute cannot be applied to a declaration}}
[[tsuki::annotate_type("bar")]] void annotated_function(); // expected-error {{'tsuki::annotate_type' attribute cannot be applied to a declaration}}
void g([[tsuki::annotate_type("bar")]] int); // expected-error {{'tsuki::annotate_type' attribute cannot be applied to a declaration}}
struct [[tsuki::annotate_type("foo")]] S; // expected-error {{'tsuki::annotate_type' attribute cannot be applied to a declaration}}
struct [[tsuki::annotate_type("foo")]] S{ // expected-error {{'tsuki::annotate_type' attribute cannot be applied to a declaration}}
  [[tsuki::annotate_type("foo")]] int member; // expected-error {{'tsuki::annotate_type' attribute cannot be applied to a declaration}}
  [[tsuki::annotate_type("foo")]] union { // expected-error {{an attribute list cannot appear here}}
    int i;
    float f;
  };
};
