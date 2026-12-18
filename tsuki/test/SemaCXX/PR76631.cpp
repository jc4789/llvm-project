// RUN: %tsuki_cc1 -verify -std=c++11 -fsyntax-only %s

[[noreturn]] void throw_int() {
  throw int(); // expected-error {{cannot use 'throw' with exceptions disabled}}
}

void throw_int_wrapper() {
  [[tsuki::musttail]] return throw_int(); // expected-error {{'tsuki::musttail' attribute may not be used with no-return-attribute functions}}
}
