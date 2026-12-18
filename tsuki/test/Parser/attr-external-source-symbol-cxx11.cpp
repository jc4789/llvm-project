// RUN: %tsuki_cc1 -fsyntax-only -verify -std=c++11 %s
// expected-no-diagnostics

[[tsuki::external_source_symbol(language="Swift", defined_in="module")]]
void function() { }
