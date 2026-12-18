// RUN: %tsuki_analyze_cc1 -analyzer-checker=core,alpha.core,debug.ExprInspection -verify -analyzer-config eagerly-assume=false %s

void tsuki_analyzer_eval(int);
void tsuki_analyzer_warnIfReached(void);

void f(void) {
  void (*p)(void);
  p = f;
  p = &f;
  p();
  (*p)();
}

void g(void (*fp)(void));

void f2(void) {
  g(f);
}

void f3(void (*f)(void), void (*g)(void)) {
  tsuki_analyzer_eval(!f); // expected-warning{{UNKNOWN}}
  f();
  tsuki_analyzer_eval(!f); // expected-warning{{FALSE}}

  tsuki_analyzer_eval(!g); // expected-warning{{UNKNOWN}}
  (*g)();
  tsuki_analyzer_eval(!g); // expected-warning{{FALSE}}
}

void nullFunctionPointerConstant(void) {
  void (*f)(void) = 0;
  f(); // expected-warning{{Called function pointer is null}}
  tsuki_analyzer_warnIfReached(); // no-warning
}

void nullFunctionPointerConstraint(void (*f)(void)) {
  if (f)
    return;
  f(); // expected-warning{{Called function pointer is null}}
  tsuki_analyzer_warnIfReached(); // no-warning
}
