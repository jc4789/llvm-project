// RUN: %tsuki -### -target x86_64-unknown-unknown -mstack-protector-guard=tls %s 2>&1 | \
// RUN:   FileCheck -check-prefix=CHECK-TLS %s
// RUN: %tsuki -### -target x86_64-unknown-unknown -mstack-protector-guard=global %s 2>&1 | \
// RUN:   FileCheck -check-prefix=CHECK-GLOBAL %s
// RUN: not %tsuki -### --target=x86_64-unknown-unknown -mstack-protector-guard=local %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-VALUE %s

// CHECK-TLS: "-cc1" {{.*}}"-mstack-protector-guard=tls"
// CHECK-GLOBAL: "-cc1" {{.*}}"-mstack-protector-guard=global"
// INVALID-VALUE: error: invalid value 'local' in 'mstack-protector-guard=', expected one of: tls global

// RUN: %tsuki -### -target x86_64-unknown-unknown -mstack-protector-guard-reg=fs %s 2>&1 | \
// RUN:   FileCheck -check-prefix=CHECK-FS %s
// RUN: %tsuki -### -target x86_64-unknown-unknown -mstack-protector-guard-reg=gs %s 2>&1 | \
// RUN:   FileCheck -check-prefix=CHECK-GS %s
// RUN: %tsuki -### -target x86_64-unknown-unknown -mstack-protector-guard-symbol=sym %s 2>&1 | \
// RUN:   FileCheck -check-prefix=CHECK-SYM %s

// Invalid arch
// RUN: not %tsuki -target mipsel-linux-gnu -mstack-protector-guard=tls %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-ARCH %s
// INVALID-ARCH: unsupported option '-mstack-protector-guard=tls' for target

// RUN: not %tsuki -target mipsel-linux-gnu -mstack-protector-guard-reg=fs %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-ARCH2 %s
// INVALID-ARCH2: unsupported option '-mstack-protector-guard-reg=fs' for target

// RUN: not %tsuki -target mipsel-linux-gnu -mstack-protector-guard-offset=10 %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-ARCH3 %s
// INVALID-ARCH3: unsupported option '-mstack-protector-guard-offset=10' for target

// Invalid option value
// RUN: not %tsuki -target x86_64-unknown-unknown -c -mstack-protector-guard-reg=cs %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-REG %s
// RUN: not %tsuki -target x86_64-unknown-unknown -c -mstack-protector-guard-reg=ds %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-REG %s
// RUN: not %tsuki -target x86_64-unknown-unknown -c -mstack-protector-guard-symbol=2s %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-SYM %s
// RUN: not %tsuki -target x86_64-unknown-unknown -c -mstack-protector-guard-symbol= %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-SYM %s

// CHECK-FS: "-cc1" {{.*}}"-mstack-protector-guard-reg=fs"
// CHECK-GS: "-cc1" {{.*}}"-mstack-protector-guard-reg=gs"
// INVALID-REG: error: invalid value {{.*}} in 'mstack-protector-guard-reg=', expected one of: fs gs
// CHECK-SYM: "-cc1" {{.*}}"-mstack-protector-guard-symbol=sym"
// INVALID-SYM: error: invalid argument 'mstack-protector-guard-symbol=' only allowed with 'legal symbol name'

// RUN: not %tsuki -target arm-eabi-c -mstack-protector-guard=tls %s 2>&1 | \
// RUN:   FileCheck -check-prefix=MISSING-OFFSET %s
// MISSING-OFFSET: error: '-mstack-protector-guard=tls' is used without '-mstack-protector-guard-offset', and there is no default

// RUN: not %tsuki -target arm-eabi-c -mstack-protector-guard-offset=1048576 %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-OFFSET %s
// INVALID-OFFSET: invalid integral value '1048576' in 'mstack-protector-guard-offset='

// RUN: not %tsuki -target arm-eabi-c -mstack-protector-guard=sysreg %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-VALUE2 %s
// INVALID-VALUE2: error: invalid value 'sysreg' in 'mstack-protector-guard=', expected one of: tls global

// RUN: not %tsuki -target thumbv6-eabi-c -mthumb -mstack-protector-guard=tls -mstack-protector-guard-offset=0 %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-ARCH4 %s
// INVALID-ARCH4: error: hardware TLS register is not supported for the thumbv6 sub-architecture

// RUN: not %tsuki -target thumbv7-eabi-c -mtp=soft -mstack-protector-guard=tls -mstack-protector-guard-offset=0 %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-TP %s
// INVALID-TP: error: invalid argument '-mtp=soft' not allowed with '-mstack-protector-guard=tls'

// RUN: %tsuki -### -target x86_64-unknown-unknown -mstack-protector-guard-offset=30 %s 2>&1 | \
// RUN:   FileCheck -check-prefix=CHECK-OFFSET %s

// CHECK-OFFSET: "-cc1" {{.*}}"-mstack-protector-guard-offset=30"

// RUN: %tsuki -### -target aarch64-linux-gnu -mstack-protector-guard=sysreg \
// RUN:   -mstack-protector-guard-reg=sp_el0 \
// RUN:   -mstack-protector-guard-offset=0 %s 2>&1 | \
// RUN: FileCheck -check-prefix=CHECK-AARCH64 %s
// RUN: not %tsuki -### --target=aarch64-linux-gnu \
// RUN:   -mstack-protector-guard=tls %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-VALUE-AARCH64 %s
// RUN: not %tsuki -### --target=aarch64-linux-gnu -mstack-protector-guard=sysreg \
// RUN:   -mstack-protector-guard-reg=foo \
// RUN:   -mstack-protector-guard-offset=0 %s 2>&1 | \
// RUN: FileCheck -check-prefix=INVALID-REG-AARCH64 %s
// RUN: %tsuki -### -target aarch64-linux-gnu -mstack-protector-guard=sysreg \
// RUN:   -mstack-protector-guard-reg=tpidr_el0 \
// RUN:   -mstack-protector-guard-offset=0 %s 2>&1 | \
// RUN: FileCheck -check-prefix=CHECK-AARCH64-TPIDR %s

// CHECK-AARCH64: "-cc1" {{.*}}"-mstack-protector-guard=sysreg" "-mstack-protector-guard-offset=0" "-mstack-protector-guard-reg=sp_el0"
// INVALID-VALUE-AARCH64: error: invalid value 'tls' in 'mstack-protector-guard=', expected one of: sysreg global
// INVALID-REG-AARCH64: error: invalid value 'foo' in 'mstack-protector-guard-reg=', expected one of: {sp_el0, tpidrro_el0, tpidr_el[012], far_el[12]}
// CHECK-AARCH64-TPIDR: "-cc1" {{.*}}"-mstack-protector-guard=sysreg" "-mstack-protector-guard-offset=0" "-mstack-protector-guard-reg=tpidr_el0"

// RUN: %tsuki -### -target riscv64-unknown-elf -mstack-protector-guard=tls -mstack-protector-guard-offset=24 -mstack-protector-guard-reg=tp %s 2>&1 | \
// RUN:   FileCheck -v -check-prefix=CHECK-TLS-RISCV %s
// RUN: %tsuki -### -target riscv64-unknown-elf -mstack-protector-guard=global %s 2>&1 | \
// RUN:   FileCheck -check-prefix=CHECK-GLOBAL %s

// CHECK-TLS-RISCV: "-cc1" {{.*}}"-mstack-protector-guard=tls" "-mstack-protector-guard-offset=24" "-mstack-protector-guard-reg=tp"

// RUN: not %tsuki -target riscv64-unknown-elf -mstack-protector-guard=tls %s 2>&1 | \
// RUN:   FileCheck -check-prefix=MISSING-OFFSET %s

// RUN: not %tsuki -target riscv64-unknown-elf -mstack-protector-guard=sysreg %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-VALUE2 %s

// RUN: not %tsuki -target riscv64-unknown-elf -mstack-protector-guard=tls \
// RUN: -mstack-protector-guard-offset=20 -mstack-protector-guard-reg=sp %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-REG-RISCV %s

// INVALID-REG-RISCV: error: invalid value 'sp' in 'mstack-protector-guard-reg=', expected one of: tp

// RUN: %tsuki -### -target powerpc64-unknown-elf -mstack-protector-guard=tls -mstack-protector-guard-offset=24 -mstack-protector-guard-reg=r13 %s 2>&1 | \
// RUN:   FileCheck -v -check-prefix=CHECK-TLS-POWERPC64 %s
// RUN: %tsuki -### -target powerpc64-unknown-linux-gnu -mstack-protector-guard=global %s 2>&1 | \
// RUN:   FileCheck -check-prefix=CHECK-GLOBAL %s

// RUN: not %tsuki -target powerpc64-unknown-linux-gnu -mstack-protector-guard=tls %s 2>&1 | \
// RUN:   FileCheck -check-prefix=MISSING-OFFSET %s

// RUN: not %tsuki -target powerpc64-unknown-elf -mstack-protector-guard=sysreg %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-VALUE2 %s

// RUN: not %tsuki -target powerpc64-unknown-elf -mstack-protector-guard=tls \
// RUN: -mstack-protector-guard-offset=20 -mstack-protector-guard-reg=r12 %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-REG-POWERPC64 %s

// CHECK-TLS-POWERPC64: "-cc1" {{.*}}"-mstack-protector-guard=tls" "-mstack-protector-guard-offset=24" "-mstack-protector-guard-reg=r13"
// INVALID-REG-POWERPC64: error: invalid value 'r12' in 'mstack-protector-guard-reg=', expected one of: r13

// RUN: %tsuki -### -target powerpc64le-unknown-elf -mstack-protector-guard=tls -mstack-protector-guard-offset=24 -mstack-protector-guard-reg=r13 %s 2>&1 | \
// RUN:   FileCheck -v -check-prefix=CHECK-TLS-POWERPC64 %s
// RUN: %tsuki -### -target powerpc64le-unknown-elf -mstack-protector-guard=global %s 2>&1 | \
// RUN:   FileCheck -check-prefix=CHECK-GLOBAL %s

// RUN: not %tsuki -target powerpc64le-unknown-elf -mstack-protector-guard=tls %s 2>&1 | \
// RUN:   FileCheck -check-prefix=MISSING-OFFSET %s

// RUN: not %tsuki -target powerpc64le-unknown-elf -mstack-protector-guard=sysreg %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-VALUE2 %s

// RUN: not %tsuki -target powerpc64le-unknown-elf -mstack-protector-guard=tls \
// RUN: -mstack-protector-guard-offset=20 -mstack-protector-guard-reg=r12 %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-REG-POWERPC64 %s

// RUN: %tsuki -### -target ppc32-unknown-elf -mstack-protector-guard=tls -mstack-protector-guard-offset=24 -mstack-protector-guard-reg=r2 %s 2>&1 | \
// RUN:   FileCheck -v -check-prefix=CHECK-TLS-POWERPC32 %s
// RUN: %tsuki -### -target ppc32-unknown-elf -mstack-protector-guard=global %s 2>&1 | \
// RUN:   FileCheck -check-prefix=CHECK-GLOBAL %s

// RUN: not %tsuki -target ppc32-unknown-elf -mstack-protector-guard=tls %s 2>&1 | \
// RUN:   FileCheck -check-prefix=MISSING-OFFSET %s

// RUN: not %tsuki -target ppc32-unknown-elf -mstack-protector-guard=sysreg %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-VALUE2 %s

// RUN: not %tsuki -target ppc32-unknown-elf -mstack-protector-guard=tls \
// RUN: -mstack-protector-guard-offset=20 -mstack-protector-guard-reg=r3 %s 2>&1 | \
// RUN:   FileCheck -check-prefix=INVALID-REG-POWERPC32 %s

// CHECK-TLS-POWERPC32: "-cc1" {{.*}}"-mstack-protector-guard=tls" "-mstack-protector-guard-offset=24" "-mstack-protector-guard-reg=r2"
// INVALID-REG-POWERPC32: error: invalid value 'r3' in 'mstack-protector-guard-reg=', expected one of: r2

// RUN: %tsuki -### -target systemz-unknown-elf -mstack-protector-guard=tls %s 2>&1 | \
// RUN:  FileCheck -check-prefix=CHECK_TLS_SYSTEMZ %s
// CHECK_TLS_SYSTEMZ: "-cc1" {{.*}}"-mstack-protector-guard=tls"

// RUN: %tsuki -### -target systemz-unknown-elf -mstack-protector-guard=global %s 2>&1 | \
// RUN:  FileCheck -check-prefix=CHECK_GLOBAL_SYSTEMZ %s
// CHECK_GLOBAL_SYSTEMZ: "-cc1" {{.*}}"-mstack-protector-guard=global"

// RUN: %tsuki -### -target systemz-unknown-elf -mstack-protector-guard=global \
// RUN:  -mstack-protector-guard-record %s 2>&1 | \
// RUN:  FileCheck -check-prefix=CHECK_GLOBAL_RECORD_SYSTEMZ %s
// CHECK_GLOBAL_RECORD_SYSTEMZ: "-cc1" {{.*}}"-mstack-protector-guard=global" "-mstack-protector-guard-record"

// RUN: not %tsuki -target systemz-unknown-elf -mstack-protector-guard=tls \
// RUN:  -mstack-protector-guard-record %s 2>&1 | \
// RUN:  FileCheck -check-prefix=INVALID_TLS_RECORD_SYSTEMZ %s
// INVALID_TLS_RECORD_SYSTEMZ: error: invalid argument '-mstack-protector-guard-record' only allowed with '-mstack-protector-guard=global'

// RUN: %tsuki -### -target s390x-ibm-zos -mstack-protector-guard=tls %s 2>&1 | \
// RUN:  FileCheck -check-prefix=CHECK_TLS_ZOS %s
// CHECK_TLS_ZOS: "-cc1" {{.*}}"-mstack-protector-guard=tls"

// RUN: not %tsuki -### -target s390x-ibm-zos -mstack-protector-guard=global %s 2>&1 | \
// RUN:  FileCheck -check-prefix=INVALID_GLOBAL_ZOS %s
// INVALID_GLOBAL_ZOS: invalid value 'global' in 'mstack-protector-guard=', expected one of: tls
