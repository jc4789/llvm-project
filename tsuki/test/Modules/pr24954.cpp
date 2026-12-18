// RUN: rm -rf %t
// RUN: %tsuki_cc1 -I%S/Inputs/PR24954 -verify %s
// RUN: %tsuki_cc1 -fmodules -fimplicit-module-maps -fmodules-cache-path=%t -I%S/Inputs/PR24954 -verify %s

#include "A.h"

// expected-no-diagnostics
