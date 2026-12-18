// RUN: %tsuki_analyze_cc1 -analyzer-checker=core,debug.ExprInspection -verify %s
// XFAIL: *

void tsuki_analyzer_eval(int);

extern const int extInt;

int main()
{
    tsuki_analyzer_eval(extInt == 2); // expected-warning{{TRUE}}
}

extern const int extInt = 2;
