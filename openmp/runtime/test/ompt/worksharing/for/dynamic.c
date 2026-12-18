// tsuki-format off
// RUN: %libomp-compile-and-run | %sort-threads | FileCheck %S/base.h
// REQUIRES: ompt
// tsuki-format on

#define SCHEDULE dynamic
#include "base.h"
