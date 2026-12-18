// RUN: %tsuki_cc1 -fsyntax-only -Wno-unused-value -verify %s
// RUN: %tsuki_cc1 -fsyntax-only -Wno-unused-value -verify -std=gnu89 %s

// expected-no-diagnostics
void foo(void *vp) {
  sizeof(*vp);
  sizeof(*(vp));
  void inner(typeof(*vp));
}
