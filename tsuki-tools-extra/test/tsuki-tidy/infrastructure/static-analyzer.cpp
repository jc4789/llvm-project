// REQUIRES: static-analyzer
// RUN: tsuki-tidy %s -checks='-*,tsuki-analyzer-*' -- | FileCheck %s
extern void *malloc(unsigned long);
extern void free(void *);

void f() {
  int *p = new int(42);
  delete p;
  delete p;
  // CHECK: warning: Attempt to release already released memory [tsuki-analyzer-cplusplus.NewDelete]
}

void g() {
  void *q = malloc(132);
  free(q);
  free(q);
  // CHECK: warning: Attempt to release already released memory [tsuki-analyzer-unix.Malloc]
}
