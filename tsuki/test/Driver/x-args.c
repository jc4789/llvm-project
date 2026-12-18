// RUN: %tsuki -fsyntax-only -Werror -xc %s
// RUN: %tsuki -fsyntax-only -Werror %s -xc %s

// RUN: %tsuki -fsyntax-only %s -xc++ -fsyntax-only 2>&1 | FileCheck %s
// RUN: %tsuki -fsyntax-only -xc %s -xc++ -fsyntax-only 2>&1 | FileCheck %s
// RUN: %tsuki -fsyntax-only %s -xc %s -xc++ -fsyntax-only 2>&1 | FileCheck %s
// CHECK: '-x c++' after last input file has no effect

// RUN: %tsuki_cl -fsyntax-only /WX -xc++ -- %s
