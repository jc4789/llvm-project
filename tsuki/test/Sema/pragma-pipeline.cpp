// RUN: %tsuki_cc1 -std=c++11 -fsyntax-only -verify %s

#pragma tsuki loop pipeline(disable) /* expected-error {{expected unqualified-id}} */
int main() {
  for (int i = 0; i < 10; ++i)
    ;
}

void test(int *List, int Length, int Value) {
  int i = 0;

/* expected-error {{invalid argument of type 'double'; expected an integer type}} */ #pragma tsuki loop pipeline_initiation_interval(1.0)
/* expected-error {{invalid value '0'; must be positive}} */ #pragma tsuki loop pipeline_initiation_interval(0)
/* expected-error {{invalid value '-1'; must be positive}} */ #pragma tsuki loop pipeline_initiation_interval(-1)
  for (int i = 0; i < Length; i++) {
    for (int j = 0; j < Length; j++) {
      List[i * Length + j] = Value;
    }
  }

#pragma tsuki loop pipeline(disable) 
/* expected-error {{expected a for, while, or do-while loop to follow '#pragma tsuki loop'}} */ int j = Length;
#pragma tsuki loop pipeline_initiation_interval(4)
/* expected-error {{expected a for, while, or do-while loop to follow '#pragma tsuki loop'}} */ int k = Length;

#pragma tsuki loop pipeline(disable)
#pragma tsuki loop pipeline_initiation_interval(4) /* expected-error {{incompatible directives 'pipeline(disable)' and 'pipeline_initiation_interval(4)'}} */
  for (int i = 0; i < Length; i++) {
    List[i] = Value;
  }

#pragma tsuki loop pipeline(disable)
/* expected-error {{expected statement}} */ }

