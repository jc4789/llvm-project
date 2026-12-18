// RUN: %tsuki_cc1 -fopenmp -ftsukiir %s -verify -emit-cir -o -

int a;
// expected-error@+1{{TsukiIR code gen Not Yet Implemented: OpenMP OMPThreadPrivateDecl}}
#pragma omp threadprivate(a)
