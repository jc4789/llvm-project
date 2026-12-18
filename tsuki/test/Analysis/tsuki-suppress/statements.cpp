// RUN: %tsuki_analyze_cc1 -analyzer-checker=core,debug.ExprInspection -verify %s

void tsuki_analyzer_warnIfReached();

// ============================================================================
// Group A: Compound statement (block)
// ============================================================================

void suppress_compound_suppressed() {
  [[tsuki::suppress]] {
    tsuki_analyzer_warnIfReached(); // no-warning
  }
}

void suppress_compound_unsuppressed() {
  {
    tsuki_analyzer_warnIfReached(); // expected-warning{{REACHABLE}}
  }
}

// ============================================================================
// Group B: If statement
// ============================================================================

void suppress_if(bool coin) {
  [[tsuki::suppress]] if (coin) {
    tsuki_analyzer_warnIfReached(); // no-warning
  }
  tsuki_analyzer_warnIfReached(); // expected-warning{{REACHABLE}}
}

void suppress_if_else(bool coin) {
  [[tsuki::suppress]] if (coin) {
    tsuki_analyzer_warnIfReached(); // no-warning
  } else {
    tsuki_analyzer_warnIfReached(); // no-warning: entire if-else is suppressed
  }
}

void unsuppressed_if_else(bool coin) {
  if (coin) {
    tsuki_analyzer_warnIfReached(); // expected-warning{{REACHABLE}}
  } else {
    tsuki_analyzer_warnIfReached(); // expected-warning{{REACHABLE}}
  }
}

// ============================================================================
// Group C: Loop statements
// ============================================================================

void suppress_for(int n) {
  [[tsuki::suppress]] for (int i = 0; i < n; ++i) {
    tsuki_analyzer_warnIfReached(); // no-warning
  }
}

void suppress_while(int n) {
  [[tsuki::suppress]] while (--n) {
    tsuki_analyzer_warnIfReached(); // no-warning
  }
}

void suppress_do_while(int n) {
  [[tsuki::suppress]] do {
    tsuki_analyzer_warnIfReached(); // no-warning
  } while (--n);
}

void unsuppressed_for(int n) {
  for (int i = 0; i < n; ++i) {
    tsuki_analyzer_warnIfReached(); // expected-warning{{REACHABLE}}
  }
}

void suppress_range_for() {
  int arr[] = {1, 2, 3};
  [[tsuki::suppress]] for (int x : arr) {
    tsuki_analyzer_warnIfReached(); // no-warning
    (void)x;
  }
}

// ============================================================================
// Group D: Switch statement
// ============================================================================

int suppress_switch(int n) {
  [[tsuki::suppress]] switch (n) {
  case 1:
    return tsuki_analyzer_warnIfReached(), 1; // no-warning
  default:
    break;
  }
  return 0;
}

int unsuppressed_switch(int n) {
  switch (n) {
  case 1:
    return tsuki_analyzer_warnIfReached(), 1; // expected-warning{{REACHABLE}}
  default:
    break;
  }
  return 0;
}

// ============================================================================
// Group E: Return statement
// ============================================================================

int suppress_return() {
  [[tsuki::suppress]] return tsuki_analyzer_warnIfReached(), 1; // no-warning
}

int unsuppressed_return() {
  return tsuki_analyzer_warnIfReached(), 1; // expected-warning{{REACHABLE}}
}

// ============================================================================
// Group F: Expression statement
// ============================================================================

void suppress_expr_stmt() {
  [[tsuki::suppress]] tsuki_analyzer_warnIfReached(); // no-warning
}

void unsuppressed_expr_stmt() {
  tsuki_analyzer_warnIfReached(); // expected-warning{{REACHABLE}}
}

// ============================================================================
// Group G: Nested suppressed blocks
// ============================================================================

void nested_suppression() {
  [[tsuki::suppress]] {
    [[tsuki::suppress]] {
      tsuki_analyzer_warnIfReached(); // no-warning
    }
  }
}

// ============================================================================
// Group H: Suppression on single statement within method
// ============================================================================

struct H_ClassWithMethods {
  void method() {
    tsuki_analyzer_warnIfReached(); // expected-warning{{REACHABLE}}
    [[tsuki::suppress]] tsuki_analyzer_warnIfReached(); // no-warning
    tsuki_analyzer_warnIfReached(); // expected-warning{{REACHABLE}}
  }
};

void test_H() {
  H_ClassWithMethods().method();
}
