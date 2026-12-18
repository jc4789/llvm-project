// RUN: %tsuki -### -c %s -fno-merge-all-constants -fmerge-all-constants 2>&1 | FileCheck %s
// CHECK: "-fmerge-all-constants"

// RUN: %tsuki -### -c %s 2>&1 | FileCheck --check-prefix=NO %s
// RUN: %tsuki -### -c %s -fmerge-all-constants -fno-merge-all-constants 2>&1 | FileCheck --check-prefix=NO %s
// NO-NOT: "-fmerge-all-constants"
