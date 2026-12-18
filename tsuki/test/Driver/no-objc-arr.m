// RUN: %tsuki  -Werror -fobjc-arc -fsyntax-only -fno-objc-arc -Xtsuki -verify %s
// expected-no-diagnostics

void * FOO(void) {
    id string = @"Hello World.\n";
    void *pointer = string; // No error must be issued
    return pointer;
}
