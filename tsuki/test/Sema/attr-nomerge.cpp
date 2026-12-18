// RUN: %tsuki_cc1 -verify -fsyntax-only %s

void bar();

void foo() {
  [[tsuki::nomerge]] bar();
  [[tsuki::nomerge(1, 2)]] bar(); // expected-error {{'tsuki::nomerge' attribute takes no arguments}}
  int x;
  [[tsuki::nomerge]] x = 10; // expected-warning {{'tsuki::nomerge' attribute is ignored because there exists no call expression inside the statement}}

  [[tsuki::nomerge]] label: bar(); // expected-error {{'tsuki::nomerge' attribute only applies to functions, statements and variables}}

}

[[tsuki::nomerge]] int f();

[[tsuki::nomerge]] static int i = f(); // expected-warning {{'tsuki::nomerge' attribute is ignored because 'i' is not a function pointer}}

[[tsuki::nomerge]] void (*j)(void);

struct [[tsuki::nomerge]] buz {}; // expected-error {{'tsuki::nomerge' attribute only applies to functions, statements and variables}}
