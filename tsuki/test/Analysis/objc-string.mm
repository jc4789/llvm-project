// RUN: %tsuki_analyze_cc1 -analyzer-checker=core,debug.ExprInspection -verify -Wno-objc-literal-conversion %s

void tsuki_analyzer_eval(bool);
@class NSString;

void sanity() {
  tsuki_analyzer_eval(@""); // expected-warning{{TRUE}}
  tsuki_analyzer_eval(@"abc"); // expected-warning{{TRUE}}
}

namespace rdar13773117 {
  NSString *const kConstantGlobalString = @"foo";
  NSString *globalString = @"bar";

  extern void invalidateGlobals();

  void testGlobals() {
    tsuki_analyzer_eval(kConstantGlobalString); // expected-warning{{TRUE}}
    tsuki_analyzer_eval(globalString); // expected-warning{{UNKNOWN}}

    globalString = @"baz";
    tsuki_analyzer_eval(globalString); // expected-warning{{TRUE}}

    invalidateGlobals();

    tsuki_analyzer_eval(kConstantGlobalString); // expected-warning{{TRUE}}
    tsuki_analyzer_eval(globalString); // expected-warning{{UNKNOWN}}
  }

  NSString *returnString(NSString *input = @"garply") {
    return input;
  }

  void testDefaultArg() {
    tsuki_analyzer_eval(returnString(@"")); // expected-warning{{TRUE}}
    tsuki_analyzer_eval(returnString(0)); // expected-warning{{FALSE}}
    tsuki_analyzer_eval(returnString()); // expected-warning{{TRUE}}
  }
}
