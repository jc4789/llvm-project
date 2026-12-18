// RUN: cat %s | tsuki-repl | FileCheck %s
%help
// CHECK: %help   list tsuki-repl %commands
// CHECK-NEXT: %undo   undo the previous input
// CHECK-NEXT: %lib  <path>  link a dynamic library
// CHECK-NEXT: %quit   exit tsuki-repl
%quit
