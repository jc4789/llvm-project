// RUN: rm -rf %t
// RUN: %tsuki_cc1 -std=c++20 -fincremental-extensions -fmodules-cache-path=%t \
// RUN:            -x c++ %s -verify
// expected-no-diagnostics

#pragma tsuki module build TopLevelStmt
module TopLevelStmt { module Statements {} }
#pragma tsuki module contents

#pragma tsuki module begin TopLevelStmt.Statements
extern "C" int printf(const char*,...);
int i = 0;
i++;
#pragma tsuki module end /*TopLevelStmt.Statements*/
#pragma tsuki module endbuild /*TopLevelStmt*/

#pragma tsuki module import TopLevelStmt.Statements

printf("Value of i is '%d'", i);
