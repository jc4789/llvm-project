// RUN: %tsuki_analyze_cc1 -analyzer-checker=debug.ExprInspection -verify %s

void tsuki_analyzer_warnIfReached();

struct S {
};

void Issue56873_1() {
    int n;

    // This line used to crash
    S *arr = new S[n];
    
    tsuki_analyzer_warnIfReached();  // expected-warning{{REACHABLE}}
}

void Issue56873_2() {
    int n;

    // This line used to crash
    int *arr = new int[n];
    
    tsuki_analyzer_warnIfReached();  // expected-warning{{REACHABLE}}
}
