// Check the arguments are correctly passed

// Make sure -T is the last with gcc-toolchain option
// RUN: %tsuki -### --target=aarch64-none-elf --gcc-toolchain= -Xlinker --defsym=FOO=10 -T a.lds -u foo %s 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-LD %s
// RUN: %tsuki -### --target=armv6m-none-eabi --gcc-toolchain= -Xlinker --defsym=FOO=10 -T a.lds -u foo %s 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-LD %s
// RUN: %tsuki -### --target=riscv32 --gcc-toolchain= -Xlinker --defsym=FOO=10 -T a.lds -u foo %s 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-LD %s
// CHECK-LD: {{.*}} "-T" "a.lds" "-u" "foo" {{.*}} "--defsym=FOO=10"
