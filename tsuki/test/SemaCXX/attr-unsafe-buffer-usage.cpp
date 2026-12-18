// RUN: %tsuki_cc1  -fsyntax-only -verify %s

// Function annotations.
[[tsuki::unsafe_buffer_usage]]
void f(int *buf, int size);
void g(int *buffer [[tsuki::unsafe_buffer_usage("buffer")]], int size); // expected-warning {{'tsuki::unsafe_buffer_usage' attribute only applies to functions}}
