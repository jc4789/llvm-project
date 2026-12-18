// RUN: %tsuki_cc1 -std=c++11 -ast-print %s -o - | FileCheck %s

void should_not_crash_1() __attribute__((no_sanitize_memory));
[[tsuki::no_sanitize_memory]] void should_not_crash_2();

// CHECK: void should_not_crash_1() __attribute__((no_sanitize("memory")));
// CHECK: {{\[\[}}tsuki::no_sanitize("memory"){{\]\]}} void should_not_crash_2();
