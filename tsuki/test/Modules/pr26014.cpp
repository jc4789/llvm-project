// RUN: rm -rf %t
// RUN: %tsuki_cc1 -I%S/Inputs/PR26014 -verify %s
// RUN: %tsuki_cc1 -fmodules -fmodule-map-file=%S/Inputs/PR26014/module.modulemap -fmodules-cache-path=%t -I%S/Inputs/PR26014 -verify %s

#include "A.h"

// expected-no-diagnostics
