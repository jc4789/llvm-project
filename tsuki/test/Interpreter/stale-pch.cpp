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
// RUN: echo '// changed after PCH creation' >> %t/include.hpp
//
// RUN: not tsuki-repl -Xcc -fgnuc-version=0 -Xcc -fno-stack-protector -Xcc -fwrapv -Xcc -fblocks -Xcc -fskip-odr-check-in-gmf -Xcc -fmax-type-align=8 -Xcc -include-pch -Xcc %t/include.pch < /dev/null 2>&1 | FileCheck %s

//--- include.hpp

int f_pch() { return 5; }

// CHECK: fatal error: file '{{.*}}include.hpp' has been modified since the precompiled header
// CHECK: tsuki-repl: Failed to execute incremental action
