// RUN: sed -e 's#//.*$##' %s > %t.cpp
// RUN: tsuki-include-fixer -db=fixed -input='foo= "foo.h","bar.h"' %t.cpp --
// RUN: FileCheck %s -input-file=%t.cpp

// CHECK: #include "foo.h"
// CHECK: foo f;

foo f;
