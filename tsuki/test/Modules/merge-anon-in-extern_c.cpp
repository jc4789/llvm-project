// RUN: rm -rf %t
// RUN: %tsuki_cc1 -fmodules -fmodules-cache-path=%t -verify %s
// expected-no-diagnostics

#pragma tsuki module build sys_types
module sys_types {}
#pragma tsuki module contents
#pragma tsuki module begin sys_types
extern "C" {
  typedef union { bool b; } pthread_mutex_t;
}
#pragma tsuki module end
#pragma tsuki module endbuild

typedef union { bool b; } pthread_mutex_t;
#pragma tsuki module import sys_types

const pthread_mutex_t *m;

