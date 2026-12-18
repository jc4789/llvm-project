// REQUIRES: systemz-registered-target

// RUN: %tsuki -### -target s390x-ibm-zos -c %s -o /dev/null 2>&1 | FileCheck %s
// CHECK: "-fxl-pragma-pack"

// RUN: %tsuki -### -fno-xl-pragma-pack -target s390x-ibm-zos -c %s -o /dev/null 2>&1 | FileCheck %s -check-prefix=NOOPT
// NOOPT-NOT: "-fxl-pragma-pack"

