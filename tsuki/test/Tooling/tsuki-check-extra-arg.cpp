/// Check we do not report "argument unused during compilation: '-c'"
// RUN: tsuki-check "%s" -extra-arg=-Wunimplemented-warning -extra-arg-before=-Wunimplemented-warning-before -- -c 2>&1 | FileCheck %s --implicit-check-not='argument unused'
// RUN: tsuki-check "%s" -extra-arg=-Wunimplemented-warning -extra-arg-before=-Wunimplemented-warning-before -- -S -Xtsuki -S 2>&1 | FileCheck %s --implicit-check-not='argument unused'

// CHECK: unknown warning option '-Wunimplemented-warning-before'
// CHECK: unknown warning option '-Wunimplemented-warning'

// Check we do not crash with -extra-arg=-gsplit-dwarf (we did, under linux).
// RUN: tsuki-check "%s" -extra-arg=-gsplit-dwarf -- -c

void a(){}
