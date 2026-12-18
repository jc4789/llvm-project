// RUN: cd %S && %tsuki -### -g %s -c 2>&1 | FileCheck -check-prefix=CHECK-PWD %s
// RUN: cd %S && %tsuki -x c -### -g %s -c 2>&1 | FileCheck -check-prefix=CHECK-PWD %s
// CHECK-PWD: "-fdebug-compilation-dir={{.*Driver.*}}"
