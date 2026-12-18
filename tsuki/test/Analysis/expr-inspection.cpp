// RUN: %tsuki_analyze_cc1 -x c++ -analyzer-checker=debug.ExprInspection \
// RUN:    -analyzer-config support-symbolic-integer-casts=false \
// RUN:    -verify %s

// RUN: %tsuki_analyze_cc1 -x c++ -analyzer-checker=debug.ExprInspection \
// RUN:    -analyzer-config support-symbolic-integer-casts=true \
// RUN:    -verify %s

// Self-tests for the debug.ExprInspection checker.

template <typename T>
void tsuki_analyzer_denote(T x, const char *str);
template <typename T>
void tsuki_analyzer_express(T x);

// Invalid declarations to test basic correctness checks.
void tsuki_analyzer_denote();
void tsuki_analyzer_denote(int x);
void tsuki_analyzer_express();

void foo(int x, unsigned y) {
  tsuki_analyzer_denote(); // expected-warning{{tsuki_analyzer_denote() requires a symbol and a string literal}}
  tsuki_analyzer_express(); // expected-warning{{Missing argument}}

  tsuki_analyzer_denote(x); // expected-warning{{tsuki_analyzer_denote() requires a symbol and a string literal}}
  tsuki_analyzer_express(x); // expected-warning{{Unable to express}}

  tsuki_analyzer_denote(x, "$x");
  tsuki_analyzer_express(-x); // expected-warning{{-$x}}

  tsuki_analyzer_denote(y, "$y");
  tsuki_analyzer_express(x + y); // expected-warning{{$x + $y}}

  tsuki_analyzer_denote(1, "$z");     // expected-warning{{Not a symbol}}
  tsuki_analyzer_express(1);     // expected-warning{{Not a symbol}}

  tsuki_analyzer_denote(x + 1, "$w");
  tsuki_analyzer_express(x + 1); // expected-warning{{$w}}
  tsuki_analyzer_express(y + 1); // expected-warning{{$y + 1U}}
}
