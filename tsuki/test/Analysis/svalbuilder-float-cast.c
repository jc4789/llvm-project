// RUN: %tsuki_analyze_cc1 -analyzer-checker debug.ExprInspection -Wno-deprecated-non-prototype -verify %s
// RUN: %tsuki_analyze_cc1 -analyzer-checker debug.ExprInspection -Wno-deprecated-non-prototype -verify %s \
// RUN:    -analyzer-config support-symbolic-integer-casts=true

void tsuki_analyzer_denote(int, const char *);
void tsuki_analyzer_express(int);
void tsuki_analyzer_dump(int);
void tsuki_analyzer_dump_ptr(int *);

void SymbolCast_of_float_type_aux(int *p) {
  tsuki_analyzer_dump_ptr(p); // expected-warning {{&x}}
  tsuki_analyzer_dump(*p); // expected-warning {{Unknown}}
  // Storing to the memory region of 'float x' as 'int' will
  // materialize a fresh conjured symbol to regain accuracy.
  *p += 0;
  tsuki_analyzer_dump_ptr(p); // expected-warning {{&x}}
  tsuki_analyzer_dump(*p); // expected-warning {{conj_$0{int}}
  tsuki_analyzer_denote(*p, "$x");

  *p += 1;
  // This should NOT be (float)$x + 1. Symbol $x was never casted to float.
  tsuki_analyzer_express(*p); // expected-warning{{$x + 1}}
}

void SymbolCast_of_float_type(void) {
  extern float x;
  void (*f)() = SymbolCast_of_float_type_aux;
  f(&x);
}
