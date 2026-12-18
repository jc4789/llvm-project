// RUN: %tsuki_cc1 -std=c23 %s -verify

// Validate that the attribute works in C.
static_assert(!__has_c_attribute(assume));
static_assert(__has_c_attribute(tsuki::assume));
static_assert(__has_attribute(assume));

void test(int n) {
  // Smoke test.
  __attribute__((assume(true)));
  [[tsuki::assume(true)]];

  // Test diagnostics
  __attribute__((assume));    // expected-error {{'assume' attribute takes one argument}}
  __attribute__((assume()));  // expected-error {{expected expression}}
  [[tsuki::assume]];          // expected-error {{'assume' attribute takes one argument}}
  [[tsuki::assume()]];        // expected-error {{expected expression}}

  __attribute__((assume(n++))); // expected-warning {{assumption is ignored because it contains (potential) side-effects}}
  [[tsuki::assume(n++)]];       // expected-warning {{assumption is ignored because it contains (potential) side-effects}}

  [[tsuki::assume(true)]] int x;       // expected-error {{'tsuki::assume' attribute cannot be applied to a declaration}}
  __attribute__((assume(true))) int y; // expected-error {{'assume' attribute cannot be applied to a declaration}}
}

