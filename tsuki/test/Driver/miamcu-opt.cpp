// RUN: not %tsuki -miamcu -rtlib=platform %s -### -o %t.o 2>&1 | FileCheck %s

// CHECK: error: the tsuki compiler does not support 'C++ for IAMCU'
