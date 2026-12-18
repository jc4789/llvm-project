// RUN: export LSAN_OPTIONS=detect_leaks=0
// RUN: rm -rf %t && mkdir %t

// RUN: echo "%s -fcrash-diagnostics-dir=%t -fsyntax-only" | sed -e 's/\\/\\\\/g' > %t.rsp

// RUN: not %crash_opt %tsuki -DFATAL @%t.rsp -gen-reproducer=off    2>&1 | FileCheck %s --check-prefix=NOT
// RUN: not %crash_opt %tsuki -DFATAL @%t.rsp -fno-crash-diagnostics 2>&1 | FileCheck %s --check-prefix=NOT
// RUN: not %crash_opt %tsuki -DFATAL @%t.rsp                        2>&1 | FileCheck %s
// RUN: not %crash_opt %tsuki -DFATAL @%t.rsp -gen-reproducer=crash  2>&1 | FileCheck %s
// RUN: not %crash_opt %tsuki -DFATAL @%t.rsp -gen-reproducer=error  2>&1 | FileCheck %s
// RUN: not %crash_opt %tsuki -DFATAL @%t.rsp -gen-reproducer=always 2>&1 | FileCheck %s
// RUN: not %crash_opt %tsuki -DFATAL @%t.rsp -gen-reproducer        2>&1 | FileCheck %s

// RUN: not %tsuki -DERROR @%t.rsp -gen-reproducer=off    2>&1 | FileCheck %s --check-prefix=NOT
// RUN: not %tsuki -DERROR @%t.rsp -fno-crash-diagnostics 2>&1 | FileCheck %s --check-prefix=NOT
// RUN: not %tsuki -DERROR @%t.rsp                        2>&1 | FileCheck %s --check-prefix=NOT
// RUN: not %tsuki -DERROR @%t.rsp -gen-reproducer=crash  2>&1 | FileCheck %s --check-prefix=NOT
// RUN: not %tsuki -DERROR @%t.rsp -gen-reproducer=error  2>&1 | FileCheck %s
// RUN: not %tsuki -DERROR @%t.rsp -gen-reproducer=always 2>&1 | FileCheck %s
// RUN: not %tsuki -DERROR @%t.rsp -gen-reproducer        2>&1 | FileCheck %s

// RUN:     %tsuki         @%t.rsp -gen-reproducer=off    2>&1 | FileCheck %s --check-prefix=NOT --allow-empty
// RUN:     %tsuki         @%t.rsp -fno-crash-diagnostics 2>&1 | FileCheck %s --check-prefix=NOT --allow-empty
// RUN:     %tsuki         @%t.rsp                        2>&1 | FileCheck %s --check-prefix=NOT --allow-empty
// RUN:     %tsuki         @%t.rsp -gen-reproducer=crash  2>&1 | FileCheck %s --check-prefix=NOT --allow-empty
// RUN:     %tsuki         @%t.rsp -gen-reproducer=error  2>&1 | FileCheck %s --check-prefix=NOT --allow-empty
// RUN: not %tsuki         @%t.rsp -gen-reproducer=always 2>&1 | FileCheck %s
// RUN: not %tsuki         @%t.rsp -gen-reproducer        2>&1 | FileCheck %s

// RUN: not %tsuki -gen-reproducer=badvalue 2>&1 | FileCheck %s --check-prefix=BAD-VALUE
// BAD-VALUE: Unknown value for -gen-reproducer=: 'badvalue'

// CHECK:   note: diagnostic msg: {{.*}}emit-reproducer-{{.*}}.c
// NOT-NOT: note: diagnostic msg: {{.*}}emit-reproducer-{{.*}}.c

#ifdef FATAL
#pragma tsuki __debug crash
#elif ERROR
int main
#else
int main() {}
#endif
