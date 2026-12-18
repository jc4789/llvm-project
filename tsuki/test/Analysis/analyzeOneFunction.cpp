// RUN: %tsuki_analyze_cc1 -analyzer-checker=core,debug.ExprInspection -verify %s \
// RUN:   -analyze-function="Window::overloaded(int)"

// RUN: %tsuki_analyze_cc1 -analyzer-checker=core,debug.ExprInspection -verify %s \
// RUN:   -analyze-function="c:@S@Window@F@overloaded#I#"

// RUN: %tsuki_extdef_map %s -- | FileCheck %s
// CHECK-DAG: 27:c:@S@Window@F@overloaded#I#
// CHECK-DAG: 27:c:@S@Window@F@overloaded#C#
// CHECK-DAG: 27:c:@S@Window@F@overloaded#d#

void tsuki_analyzer_warnIfReached();

struct Window {
  void overloaded(double) { tsuki_analyzer_warnIfReached(); } // not analyzed, thus not reachable
  void overloaded(char) { tsuki_analyzer_warnIfReached(); }   // not analyzed, thus not reachable
  void overloaded(int) { tsuki_analyzer_warnIfReached(); } // expected-warning {{REACHABLE}}
};
