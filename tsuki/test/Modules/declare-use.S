// RUN: rm -rf %t
// RUN: %tsuki -fmodule-maps -fmodules-cache-path=%t -fmodules-decluse -fmodule-name=XS -I %S/Inputs/declare-use -S %s -Xtsuki -verify
// expected-no-diagnostics

#include "s.h"
