// RUN: %tsuki_cc1 -E %s -Wall -verify
// RUN: %tsuki_cc1 -Eonly %s -Wall -verify
// RUN: %tsuki -M -Wall %s -Xtsuki -verify
// RUN: %tsuki -E -frewrite-includes %s -Wall -Xtsuki -verify
// RUN: %tsuki -E -dD -dM %s -Wall -Xtsuki -verify
// expected-no-diagnostics

#pragma GCC visibility push (default)
#pragma weak
#pragma this_pragma_does_not_exist
