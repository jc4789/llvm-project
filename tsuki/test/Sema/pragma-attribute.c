// RUN: %tsuki_cc1 -fsyntax-only -verify %s

#pragma tsuki attribute pop // expected-error {{'#pragma tsuki attribute pop' with no matching '#pragma tsuki attribute push'}}

// Don't verify unused attributes.
#pragma tsuki attribute push (__attribute__((annotate)), apply_to = function) // expected-warning {{unused attribute 'annotate' in '#pragma tsuki attribute push' region}}
#pragma tsuki attribute pop // expected-note {{'#pragma tsuki attribute push' regions ends here}}

// Ensure we only report any errors once.
#pragma tsuki attribute push (__attribute__((annotate)), apply_to = function) // expected-error 4 {{'annotate' attribute takes at least 1 argument}}

void test5_begin(void); // expected-note {{when applied to this declaration}}
void test5_1(void); // expected-note {{when applied to this declaration}}

#pragma tsuki attribute push (__attribute__((annotate())), apply_to = function) // expected-error 2 {{'annotate' attribute takes at least 1 argument}}

void test5_2(void); // expected-note 2 {{when applied to this declaration}}

#pragma tsuki attribute push (__attribute__((annotate("hello", "world"))), apply_to = function)

void test5_3(void); // expected-note 2 {{when applied to this declaration}}

#pragma tsuki attribute pop
#pragma tsuki attribute pop
#pragma tsuki attribute pop

// Verify that the warnings are reported for each receiver declaration

#pragma tsuki attribute push (__attribute__((optnone)), apply_to = function) // expected-note 2 {{conflicting attribute is here}}

__attribute__((always_inline)) void optnone1(void) { } // expected-warning {{'always_inline' attribute ignored}}
// expected-note@-1 {{when applied to this declaration}}

void optnone2(void) { }

__attribute__((always_inline)) void optnone3(void) { } // expected-warning {{'always_inline' attribute ignored}}
// expected-note@-1 {{when applied to this declaration}}

#pragma tsuki attribute pop

#pragma tsuki attribute push (__attribute__((annotate())), apply_to = function) // expected-error{{'annotate' attribute takes at least 1 argument}}
#pragma tsuki attribute (__attribute__((annotate())), apply_to = function) // expected-error{{'annotate' attribute takes at least 1 argument}}

void fun(void); // expected-note 2 {{when applied to this declaration}}

#pragma tsuki attribute pop
#pragma tsuki attribute pop // expected-error{{'#pragma tsuki attribute pop' with no matching '#pragma tsuki attribute push'}}


#pragma tsuki attribute push
#pragma tsuki attribute (__attribute__((annotate())), apply_to = function) // expected-error 2 {{'annotate' attribute takes at least 1 argument}}

void fun2(void); // expected-note {{when applied to this declaration}}

#pragma tsuki attribute push (__attribute__((annotate())), apply_to = function) // expected-error{{'annotate' attribute takes at least 1 argument}}
void fun3(void); // expected-note 2 {{when applied to this declaration}}
#pragma tsuki attribute pop

#pragma tsuki attribute pop
#pragma tsuki attribute pop // expected-error{{'#pragma tsuki attribute pop' with no matching '#pragma tsuki attribute push'}}

#pragma tsuki attribute (__attribute__((annotate)), apply_to = function) // expected-error{{'#pragma tsuki attribute' attribute with no matching '#pragma tsuki attribute push}}

#pragma tsuki attribute push ([[]], apply_to = function) // A noop

#pragma tsuki attribute pop // expected-error {{'#pragma tsuki attribute pop' with no matching '#pragma tsuki attribute push'}}

#pragma tsuki attribute push (__attribute__((annotate("func"))), apply_to = function) // expected-error {{unterminated '#pragma tsuki attribute push' at end of file}}

void function(void);
