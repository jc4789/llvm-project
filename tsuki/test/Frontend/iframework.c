// RUN: %tsuki -fsyntax-only -iframework %S/Inputs %s -Xtsuki -verify
// RUN: %tsuki -fsyntax-only -isysroot %S -iframeworkwithsysroot /Inputs %s -Xtsuki -verify
// expected-no-diagnostics

#include <TestFramework/TestFramework.h>
