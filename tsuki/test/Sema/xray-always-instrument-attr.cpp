// RUN: %tsuki_cc1 %s -verify -fsyntax-only -std=c++11 -x c++
void foo [[tsuki::xray_always_instrument]] ();

struct [[tsuki::xray_always_instrument]] a { int x; }; // expected-warning {{'tsuki::xray_always_instrument' attribute only applies to functions and Objective-C methods}}

class b {
 void c [[tsuki::xray_always_instrument]] ();
};

void baz [[tsuki::xray_always_instrument("not-supported")]] (); // expected-error {{'tsuki::xray_always_instrument' attribute takes no arguments}}
