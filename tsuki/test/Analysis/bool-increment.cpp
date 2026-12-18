// RUN: %tsuki_analyze_cc1 -analyzer-checker=debug.ExprInspection -verify -std=c++98 -Wno-deprecated %s
// RUN: %tsuki_analyze_cc1 -analyzer-checker=debug.ExprInspection -verify -std=c++11 -Wno-deprecated %s
// RUN: %tsuki_analyze_cc1 -analyzer-checker=debug.ExprInspection -verify -std=c++14 -Wno-deprecated %s

extern void tsuki_analyzer_eval(bool);

void test_bool_value() {
  {
    bool b = true;
    tsuki_analyzer_eval(b == 1); // expected-warning{{TRUE}}
  }

  {
    bool b = false;
    tsuki_analyzer_eval(b == 0); // expected-warning{{TRUE}}
  }

  {
    bool b = -10;
    tsuki_analyzer_eval(b == 1); // expected-warning{{TRUE}}
  }

  {
    bool b = 10;
    tsuki_analyzer_eval(b == 1); // expected-warning{{TRUE}}
  }

  {
    bool b = 10;
    b++;
    tsuki_analyzer_eval(b == 1); // expected-warning{{TRUE}}
  }

  {
    bool b = 0;
    b++;
    tsuki_analyzer_eval(b == 1); // expected-warning{{TRUE}}
  }
}

void test_bool_increment() {
  {
    bool b = true;
    b++;
    tsuki_analyzer_eval(b); // expected-warning{{TRUE}}
  }

  {
    bool b = false;
    b++;
    tsuki_analyzer_eval(b); // expected-warning{{TRUE}}
  }

  {
    bool b = true;
    ++b;
    tsuki_analyzer_eval(b); // expected-warning{{TRUE}}
  }

  {
    bool b = false;
    ++b;
    tsuki_analyzer_eval(b); // expected-warning{{TRUE}}
  }

  {
    bool b = 0;
    ++b;
    tsuki_analyzer_eval(b); // expected-warning{{TRUE}}
  }

  {
    bool b = 10;
    ++b;
    ++b;
    tsuki_analyzer_eval(b); // expected-warning{{TRUE}}
  }

  {
    bool b = -10;
    ++b;
    tsuki_analyzer_eval(b); // expected-warning{{TRUE}}
  }
}
