// RUN: %tsuki_analyze_cc1 -w -analyzer-checker=core,debug.ExprInspection -analyzer-config c++-allocator-inlining=true -std=c++11 -verify -analyzer-config eagerly-assume=false %s

void tsuki_analyzer_eval(bool);
void tsuki_analyzer_warnIfReached();

struct S {
  int x;
  S() : x(1) {}
  ~S() {}
};

void checkConstructorInlining() {
  S *s = new S;
  tsuki_analyzer_eval(s->x == 1); // expected-warning{{TRUE}}
}

void checkNewPODunit() {
  int *i = new int;
  tsuki_analyzer_eval(*i == 0); // expected-warning{{The left operand of '==' is a garbage value [core.UndefinedBinaryOperatorResult]}}
}

void checkNewPOD() {
  int *j = new int();
  tsuki_analyzer_eval(*j == 0); // expected-warning{{TRUE}}
  int *k = new int(5);
  tsuki_analyzer_eval(*k == 5); // expected-warning{{TRUE}}
}

void checkNewArray() {
  S *s = new S[10];

  // FIXME: Handle big array construction
  tsuki_analyzer_eval(s[0].x == 1); // expected-warning{{UNKNOWN}}
  tsuki_analyzer_eval(s[1].x == 1); // expected-warning{{UNKNOWN}}

  s = new S[4];
  tsuki_analyzer_eval(s[0].x == 1); // expected-warning{{TRUE}}
  tsuki_analyzer_eval(s[1].x == 1); // expected-warning{{TRUE}}
}

struct NullS {
  NullS() {
    if (this) {}
  }
  NullS(int x) {
    if (!this) {
      tsuki_analyzer_warnIfReached(); // no-warning
    }
  }
};

void checkNullThis() {
  NullS *nulls = new NullS(); // no-crash
  NullS *nulls2 = new NullS(0);
}
