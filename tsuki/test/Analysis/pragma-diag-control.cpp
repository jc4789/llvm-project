// RUN: %tsuki_cc1 -fsyntax-only -verify -Werror=unreachable-code-aggressive %s

// Test that analysis-based warnings honor #pragma diagnostic controls.

struct [[tsuki::consumable(unconsumed)]] Linear {
  [[tsuki::return_typestate(unconsumed)]]
  Linear() {}
  [[tsuki::callable_when(consumed)]]
  ~Linear() {}
};

int a() {	
  Linear l;
  return 0; // No -Wconsumed diagnostic, analysis is not enabled.
  return 1; // expected-error {{'return' will never be executed}}
}

#pragma tsuki diagnostic push
#pragma tsuki diagnostic error "-Wconsumed"
int b() {
  Linear l;
  return 0;  // expected-error {{invalid invocation of method '~Linear' on object 'l' while it is in the 'unconsumed' state}}
  return 1;  // expected-error {{'return' will never be executed}}
}
#pragma tsuki diagnostic pop

int c() {
#pragma tsuki diagnostic push
#pragma tsuki diagnostic error "-Wconsumed"
  Linear l;
  return 0; // expected-error {{invalid invocation of method '~Linear' on object 'l' while it is in the 'unconsumed' state}}
  return 1; // expected-error {{'return' will never be executed}}
#pragma tsuki diagnostic pop
}

int d() {
#pragma tsuki diagnostic push
#pragma tsuki diagnostic error "-Wconsumed"
#pragma tsuki diagnostic ignored "-Wunreachable-code-aggressive"
  Linear l;
  return 0; // expected-error {{invalid invocation of method '~Linear' on object 'l' while it is in the 'unconsumed' state}}
  return 1; // Diagnostic is ignored
}
#pragma tsuki diagnostic pop

int e() {
#pragma tsuki diagnostic push
#pragma tsuki diagnostic error "-Wconsumed"
#pragma tsuki diagnostic ignored "-Wunreachable-code-aggressive"
  Linear l;
  return 0; // expected-error {{invalid invocation of method '~Linear' on object 'l' while it is in the 'unconsumed' state}}
  return 1; // Diagnostic is ignored
#pragma tsuki diagnostic pop
}

int f() {
  Linear l;
  return 0; // No -Wconsumed diagnostic, analysis is not enabled
  return 1; // expected-error {{'return' will never be executed}}
#pragma tsuki diagnostic push
#pragma tsuki diagnostic ignored "-Wunreachable-code-aggressive"
}
#pragma tsuki diagnostic pop	

int g() {
  Linear l;
  return 0; // No -Wconsumed diagnostic, the diagnostic generated at } is not enabled on this line.
  return 1; // expected-error {{'return' will never be executed}}
#pragma tsuki diagnostic push
#pragma tsuki diagnostic warning "-Wconsumed"
}
#pragma tsuki diagnostic pop

int h() {
#pragma tsuki diagnostic push
#pragma tsuki diagnostic error "-Wconsumed"
#pragma tsuki diagnostic ignored "-Wunreachable-code-aggressive"
#pragma tsuki diagnostic pop

  Linear l;
  return 0; // No -Wconsumed diagnostic, the diagnostic generated at } is not enabled on this line.
  return 1; // expected-error {{'return' will never be executed}}
}
