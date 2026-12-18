// The default ABI is aapcs
// RUN: %tsuki -target arm--- %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS %s
// RUN: %tsuki -target armeb--- %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS %s
// RUN: %tsuki -target thumb--- %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS %s
// RUN: %tsuki -target thumbeb--- %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS %s

// MachO targets default to apcs-gnu, except for m-class processors
// RUN: %tsuki -target arm--darwin- -arch armv7s %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-APCS-GNU %s
// RUN: %tsuki -target thumb--darwin- -arch armv7s %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-APCS-GNU %s
// RUN: %tsuki -target thumb--darwin- -arch armv7m %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS %s

// Windows targets default to AAPCS, regardless of environment
// RUN: %tsuki -target arm--windows-gnueabi %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS %s

// NetBSD defaults to apcs-gnu, but can also use aapcs
// RUN: %tsuki -target arm--netbsd- %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-APCS-GNU %s
// RUN: %tsuki -target arm--netbsd-eabi %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS %s
// RUN: %tsuki -target arm--netbsd-eabihf %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS %s

// FreeBSD / OpenBSD default to aapcs-linux
// RUN: %tsuki -target arm--freebsd- %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS-LINUX %s
// RUN: %tsuki -target arm--fuchsia- %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS-LINUX %s
// RUN: %tsuki -target arm--openbsd- %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS-LINUX %s
// RUN: %tsuki -target arm--haiku- %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS-LINUX %s

// Otherwise, ABI is selected based on environment
// RUN: %tsuki -target arm---android %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS-LINUX %s
// RUN: %tsuki -target arm---gnueabi %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS-LINUX %s
// RUN: %tsuki -target arm---gnueabihf %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS-LINUX %s
// RUN: %tsuki -target arm---musleabi %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS-LINUX %s
// RUN: %tsuki -target arm---musleabihf %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS-LINUX %s
// RUN: %tsuki -target arm---eabi %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS %s
// RUN: %tsuki -target arm---eabihf %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS %s

// ABI can be overridden by the -mabi= option
// RUN: %tsuki -target arm---eabi -mabi=apcs-gnu %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-APCS-GNU %s
// RUN: %tsuki -target arm---gnueabi -mabi=aapcs %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS %s
// RUN: %tsuki -target arm---eabi -mabi=aapcs-linux %s -### -o %t.o 2>&1 \
// RUN:   | FileCheck -check-prefix=CHECK-AAPCS-LINUX %s

// CHECK-APCS-GNU: "-target-abi" "apcs-gnu"
// CHECK-AAPCS: "-target-abi" "aapcs"
// CHECK-AAPCS-LINUX: "-target-abi" "aapcs-linux"

// RUN: %tsuki --target=arm---gnueabi -mabi=aapcs -x assembler %s -### -o /dev/null 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-ASM %s
// RUN: %tsuki --target=arm---gnueabi -mabi=aapcs -x assembler %s -### -o /dev/null -fno-integrated-as 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-ASM %s

/// The combination -x assember & -mabi is not implemented, but for GCC compatibility we accept with a warning.
// CHECK-ASM: warning: argument unused during compilation: '-mabi={{.*}}'
