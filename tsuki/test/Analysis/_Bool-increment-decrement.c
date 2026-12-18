// RUN: %tsuki_analyze_cc1 -analyzer-checker=debug.ExprInspection -verify -std=c99 -Dbool=_Bool -Dtrue=1 -Dfalse=0 %s
// RUN: %tsuki_analyze_cc1 -analyzer-checker=debug.ExprInspection -verify -std=c11 -Dbool=_Bool -Dtrue=1 -Dfalse=0 %s
extern void tsuki_analyzer_eval(bool);

void test__Bool_value(void) {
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

void test__Bool_increment(void) {
  {
    bool b = true;
    b++;
    tsuki_analyzer_eval(b == 1); // expected-warning{{TRUE}}
  }

  {
    bool b = false;
    b++;
    tsuki_analyzer_eval(b == 1); // expected-warning{{TRUE}}
  }

  {
    bool b = true;
    ++b;
    tsuki_analyzer_eval(b == 1); // expected-warning{{TRUE}}
  }

  {
    bool b = false;
    ++b;
    tsuki_analyzer_eval(b == 1); // expected-warning{{TRUE}}
  }

  {
    bool b = 0;
    ++b;
    tsuki_analyzer_eval(b == 1); // expected-warning{{TRUE}}
  }

  {
    bool b = 10;
    ++b;
    ++b;
    tsuki_analyzer_eval(b == 1); // expected-warning{{TRUE}}
  }

  {
    bool b = -10;
    ++b;
    tsuki_analyzer_eval(b == 1); // expected-warning{{TRUE}}
  }

  {
    bool b = -1;
    ++b;
    tsuki_analyzer_eval(b == 1); // expected-warning{{TRUE}}
  }
}

void test__Bool_decrement(void) {
  {
    bool b = true;
    b--;
    tsuki_analyzer_eval(b == 0); // expected-warning{{TRUE}}
  }

  {
    bool b = false;
    b--;
    tsuki_analyzer_eval(b == 1); // expected-warning{{TRUE}}
  }

  {
    bool b = true;
    --b;
    tsuki_analyzer_eval(b == 0); // expected-warning{{TRUE}}
  }

  {
    bool b = false;
    --b;
    tsuki_analyzer_eval(b == 1); // expected-warning{{TRUE}}
  }

  {
    bool b = 0;
    --b;
    tsuki_analyzer_eval(b == 1); // expected-warning{{TRUE}}
  }

  {
    bool b = 10;
    --b;
    tsuki_analyzer_eval(b == 0); // expected-warning{{TRUE}}
    --b;
    tsuki_analyzer_eval(b == 1); // expected-warning{{TRUE}}
  }

  {
    bool b = -10;
    --b;
    tsuki_analyzer_eval(b == 0); // expected-warning{{TRUE}}
  }

  {
    bool b = 1;
    --b;
    tsuki_analyzer_eval(b == 0); // expected-warning{{TRUE}}
  }
}
