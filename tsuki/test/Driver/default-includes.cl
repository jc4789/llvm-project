// RUN: %tsuki %s -Xtsuki -verify -fsyntax-only
// RUN: %tsuki %s -cl-no-stdinc -Xtsuki -verify -DNOINC -fsyntax-only

#ifndef NOINC
//expected-no-diagnostics
#endif

void test() {
int i = get_global_id(0);
#ifdef NOINC
//expected-error@-2{{use of undeclared identifier 'get_global_id'}}
#endif
}
