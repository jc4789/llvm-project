// Check the default config.
// RUN: %tsuki_analyze_cc1 -analyzer-checker=debug.ConfigDumper 2>&1 \
// RUN: | FileCheck %s --match-full-lines
// CHECK: crosscheck-with-z3-max-attempts-per-query = 3

// DEFINE: %{mocked_tsuki} =                                          \
// DEFINE: env LD_PRELOAD="%llvmshlibdir/MockZ3SolverCheck%pluginext" \
// DEFINE: %tsuki_analyze_cc1 %s                                      \
// DEFINE:   -analyzer-config crosscheck-with-z3=true                 \
// DEFINE:   -analyzer-checker=core

// DEFINE: %{attempts} = -analyzer-config crosscheck-with-z3-max-attempts-per-query

// RUN: not %tsuki_analyze_cc1 %{attempts}=0 2>&1 | FileCheck %s --check-prefix=VERIFY-INVALID
// VERIFY-INVALID: invalid input for analyzer-config option 'crosscheck-with-z3-max-attempts-per-query', that expects a positive value

// RUN: env Z3_SOLVER_RESULTS="UNDEF"             %{mocked_tsuki} %{attempts}=1 -verify=refuted
// RUN: env Z3_SOLVER_RESULTS="UNSAT"             %{mocked_tsuki} %{attempts}=1 -verify=refuted
// RUN: env Z3_SOLVER_RESULTS="SAT"               %{mocked_tsuki} %{attempts}=1 -verify=accepted

// RUN: env Z3_SOLVER_RESULTS="UNDEF,UNDEF"       %{mocked_tsuki} %{attempts}=2 -verify=refuted
// RUN: env Z3_SOLVER_RESULTS="UNDEF,UNSAT"       %{mocked_tsuki} %{attempts}=2 -verify=refuted
// RUN: env Z3_SOLVER_RESULTS="UNDEF,SAT"         %{mocked_tsuki} %{attempts}=2 -verify=accepted

// RUN: env Z3_SOLVER_RESULTS="UNDEF,UNDEF,UNDEF" %{mocked_tsuki} %{attempts}=3 -verify=refuted
// RUN: env Z3_SOLVER_RESULTS="UNDEF,UNDEF,UNSAT" %{mocked_tsuki} %{attempts}=3 -verify=refuted
// RUN: env Z3_SOLVER_RESULTS="UNDEF,UNDEF,SAT"   %{mocked_tsuki} %{attempts}=3 -verify=accepted


// REQUIRES: z3, z3-mock, asserts, system-linux

// refuted-no-diagnostics

int div_by_zero_test(int b) {
  if (b) {}
  return 100 / b; // accepted-warning {{Division by zero}}
}
