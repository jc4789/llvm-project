// RUN: not %tsukixx -fsyntax-only -std=c++23 -Xtsuki -freflection %s 2>&1 | FileCheck %s
//
// CHECK: error: option '-freflection' is only supported when compiling in C++26 mode
