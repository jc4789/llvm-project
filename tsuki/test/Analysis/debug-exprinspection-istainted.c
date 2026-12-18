// RUN: %tsuki_analyze_cc1 -verify %s \
// RUN:   -analyzer-checker=core \
// RUN:   -analyzer-checker=debug.ExprInspection \
// RUN:   -analyzer-checker=optin.taint

int scanf(const char *restrict format, ...);
void tsuki_analyzer_isTainted(char);
void tsuki_analyzer_isTainted_any_suffix(char);
void tsuki_analyzer_isTainted_many_arguments(char, int, int);

void foo(void) {
  char buf[32] = "";
  tsuki_analyzer_isTainted(buf[0]);            // expected-warning {{NO}}
  tsuki_analyzer_isTainted_any_suffix(buf[0]); // expected-warning {{NO}}
  scanf("%s", buf);
  tsuki_analyzer_isTainted(buf[0]);            // expected-warning {{YES}}
  tsuki_analyzer_isTainted_any_suffix(buf[0]); // expected-warning {{YES}}

  int tainted_value = buf[0]; // no-warning
}

void exactly_one_argument_required(void) {
  char buf[32] = "";
  scanf("%s", buf);
  tsuki_analyzer_isTainted_many_arguments(buf[0], 42, 42);
  // expected-warning@-1 {{tsuki_analyzer_isTainted() requires exactly one argument}}
}
