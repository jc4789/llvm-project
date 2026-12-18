// RUN: mkdir -p %t
// RUN: %tsuki -std=c++20 -xc++-module %s -Xtsuki -verify --precompile -o %t/tmp.pcm
// not modules

// expected-error@* {{missing 'export module' declaration in module interface unit}}
