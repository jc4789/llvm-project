// REQUIRES: host-supports-jit
// UNSUPPORTED: system-aix
//
// RUN: rm -rf %t
// RUN: mkdir -p %t
// RUN: split-file %s %t
//
// RUN: %if system-windows %{ \
// RUN: %tsuki -fmax-type-align=16 -Xtsuki -fdeprecated-macro -fno-stack-protector -Xtsuki -fwrapv -Xtsuki -fblocks -Xtsuki -fskip-odr-check-in-gmf -fexceptions -fcxx-exceptions -fgnuc-version=0 -target %host-jit-triple -Xtsuki -fblocks -Xtsuki -fmax-type-align=8 -Xtsuki -fincremental-extensions -Xtsuki -emit-pch -x c++-header -o %t/include.pch %t/include.hpp \
// RUN: %} \
// RUN: %else %{ \
// RUN: %tsuki -fPIC -fmax-type-align=16 -Xtsuki -fdeprecated-macro -fno-stack-protector -Xtsuki -fwrapv -Xtsuki -fblocks -Xtsuki -fskip-odr-check-in-gmf -fexceptions -fcxx-exceptions -fgnuc-version=0 -target %host-jit-triple -Xtsuki -fblocks -Xtsuki -fmax-type-align=8 -Xtsuki -fincremental-extensions -Xtsuki -emit-pch -x c++-header -o %t/include.pch %t/include.hpp \
// RUN: %}
//
// RUN: cat %t/main.cpp \
// RUN:     | tsuki-repl -Xcc -fgnuc-version=0 -Xcc -fno-stack-protector -Xcc -fwrapv -Xcc -fblocks -Xcc -fskip-odr-check-in-gmf -Xcc -fmax-type-align=8 -Xcc -include-pch -Xcc %t/include.pch \
// RUN:     | FileCheck %s

//--- include.hpp

int f_pch() { return 5; }

//--- main.cpp

extern "C" int printf(const char *, ...);
printf("f_pch = %d\n", f_pch());

// CHECK: f_pch = 5
