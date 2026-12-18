// RUN: %tsuki_cc1 -verify -fsyntax-only %s

[[tsuki::no_outline]] int a; // expected-error {{'tsuki::no_outline' attribute only applies to functions}}

[[tsuki::no_outline]] void t1(void);

[[tsuki::no_outline(2)]] void t2(void); // expected-error {{'tsuki::no_outline' attribute takes no arguments}}
