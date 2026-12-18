// RUN: %tsuki_cc1 -fsyntax-only -verify %s

#if !__has_extension(pragma_tsuki_attribute_namespaces)
#error
#endif

#pragma tsuki attribute MyNamespace.push (__attribute__((annotate)), apply_to=function) // expected-error 2 {{'annotate' attribute}}

int some_func(void); // expected-note{{when applied to this declaration}}

#pragma tsuki attribute pop // expected-error{{'#pragma tsuki attribute pop' with no matching '#pragma tsuki attribute push'}}
#pragma tsuki attribute NotMyNamespace.pop // expected-error{{'#pragma tsuki attribute NotMyNamespace.pop' with no matching '#pragma tsuki attribute NotMyNamespace.push'}}

#pragma tsuki attribute MyOtherNamespace.push (__attribute__((annotate)), apply_to=function) // expected-error 2 {{'annotate' attribute}}

int some_other_func(void); // expected-note 2 {{when applied to this declaration}}

// Out of order!
#pragma tsuki attribute MyNamespace.pop

int some_other_other_func(void); // expected-note 1 {{when applied to this declaration}}

#pragma tsuki attribute MyOtherNamespace.pop

#pragma tsuki attribute Misc. () // expected-error{{namespace can only apply to 'push' or 'pop' directives}} expected-note {{omit the namespace to add attributes to the most-recently pushed attribute group}}

#pragma tsuki attribute Misc push // expected-error{{expected '.' after pragma attribute namespace 'Misc'}}

// Test how pushes with namespaces interact with pushes without namespaces.

#pragma tsuki attribute Merp.push (__attribute__((annotate)), apply_to=function) // expected-error{{'annotate' attribute}}
#pragma tsuki attribute push (__attribute__((annotate)), apply_to=function) // expected-warning {{unused attribute}}
#pragma tsuki attribute pop // expected-note{{ends here}}
int test(void); // expected-note{{when applied to this declaration}}
#pragma tsuki attribute Merp.pop

#pragma tsuki attribute push (__attribute__((annotate)), apply_to=function) // expected-warning {{unused attribute}}
#pragma tsuki attribute Merp.push (__attribute__((annotate)), apply_to=function) // expected-error{{'annotate' attribute}}
#pragma tsuki attribute pop // expected-note{{ends here}}
int test2(void); // expected-note{{when applied to this declaration}}
#pragma tsuki attribute Merp.pop
