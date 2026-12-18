// RUN: %tsuki_cc1 -std=c++11 -verify %s

// Note that this puts the expected lines before the directives to work around
// limitations in the -verify mode.

void test(int *List, int Length, int Value) {
  int i = 0;

#pragma tsuki loop pipeline(disable)
  for (int i = 0; i < Length; i++) {
    List[i] = Value;
  }

#pragma tsuki loop pipeline_initiation_interval(10)
  for (int i = 0; i < Length; i++) {
    List[i] = Value;
  }

/* expected-error {{expected ')'}} */ #pragma tsuki loop pipeline(disable
/* expected-error {{invalid argument; expected 'disable'}} */ #pragma tsuki loop pipeline(enable)
/* expected-error {{invalid argument; expected 'disable'}} */ #pragma tsuki loop pipeline(error)
/* expected-error {{expected '('}} */ #pragma tsuki loop pipeline disable
/* expected-error {{missing argument; expected an integer value}} */ #pragma tsuki loop pipeline_initiation_interval()
/* expected-error {{use of undeclared identifier 'error'}} */ #pragma tsuki loop pipeline_initiation_interval(error)
/* expected-error {{expected '('}} */ #pragma tsuki loop pipeline_initiation_interval 1 2
/* expected-error {{expected ')'}} */ #pragma tsuki loop pipeline_initiation_interval(1
  for (int i = 0; i < Length; i++) {
    for (int j = 0; j < Length; j++) {
      List[i * Length + j] = Value;
    }
  }

}
