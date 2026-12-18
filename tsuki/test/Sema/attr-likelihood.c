// RUN: %tsuki_cc1 %s -fsyntax-only -verify

void g(void) {
  if (1)
    [[tsuki::likely]] {}
}
void m(void) {
  [[tsuki::likely]] int x = 42; // expected-error {{'tsuki::likely' attribute cannot be applied to a declaration}}

  if (x)
    [[tsuki::unlikely]] {}
  if (x) {
    [[tsuki::unlikely]];
  }
  switch (x) {
  case 1:
    [[tsuki::likely]] {}
    break;
    [[tsuki::likely]] case 2 : case 3 : {}
    break;
  }

  do {
    [[tsuki::unlikely]];
  } while (x);
  do
    [[tsuki::unlikely]] {}
  while (x);
  do { // expected-note {{to match this 'do'}}
  }
  [[tsuki::unlikely]] while (x); // expected-error {{expected 'while' in do/while loop}}
  for (;;)
    [[tsuki::unlikely]] {}
  for (;;) {
    [[tsuki::unlikely]];
  }
  while (x)
    [[tsuki::unlikely]] {}
  while (x) {
    [[tsuki::unlikely]];
  }

  if (x)
    goto lbl;

  // FIXME: allow the attribute on the label
  [[tsuki::unlikely]] lbl : // expected-error {{'tsuki::unlikely' attribute cannot be applied to a declaration}}
  [[tsuki::likely]] x = x + 1;

  [[tsuki::likely]]++ x;
}
