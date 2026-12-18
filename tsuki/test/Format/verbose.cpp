// RUN: tsuki-format -verbose 2> %t.stderr
// RUN: not grep "Formatting" %t.stderr
// RUN: tsuki-format %s 2> %t.stderr
// RUN: not grep "Formatting" %t.stderr
// RUN: tsuki-format %s -verbose 2> %t.stderr
// RUN: grep -E "Formatting (.*)verbose.cpp(.*)" %t.stderr
// RUN: tsuki-format %s -verbose=false 2> %t.stderr
// RUN: not grep "Formatting" %t.stderr

int a;
