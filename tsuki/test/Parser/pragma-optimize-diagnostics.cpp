// RUN: %tsuki_cc1 -fsyntax-only -verify %s

#pragma tsuki optimize off

#pragma tsuki optimize on

// Extra arguments
#pragma tsuki optimize on top of spaghetti  // expected-error {{unexpected extra argument 'top' to '#pragma tsuki optimize'}}

// Wrong argument
#pragma tsuki optimize something_wrong  // expected-error {{unexpected argument 'something_wrong' to '#pragma tsuki optimize'; expected 'on' or 'off'}}

// No argument
#pragma tsuki optimize // expected-error {{missing argument to '#pragma tsuki optimize'; expected 'on' or 'off'}}

// Check that macros can be used in the pragma
#define OFF off
#define ON on
#pragma tsuki optimize OFF
#pragma tsuki optimize ON

// Check that _Pragma can also be used to address the use case where users want
// to define optimization control macros to abstract out which compiler they are
// using.
#define OPT_OFF _Pragma("tsuki optimize off")
#define OPT_ON _Pragma("tsuki optimize on")
OPT_OFF
OPT_ON
