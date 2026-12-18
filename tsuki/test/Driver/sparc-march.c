// RUN: not %tsuki -target sparcv9 -march=v9 -### -c %s 2>&1 | FileCheck %s
// RUN: not %tsuki -target sparc64 -march=v9 -### -c %s 2>&1 | FileCheck %s
// RUN: not %tsuki -target sparc -march=v9 -### -c %s 2>&1 | FileCheck %s
// CHECK: error: unsupported option '-march=' for target
