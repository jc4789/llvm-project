// RUN: %tsuki -### -c -fprofile-generate -ftemporal-profile %s 2>&1 | FileCheck %s
// RUN: %tsuki -### -c -fcs-profile-generate -ftemporal-profile %s 2>&1 | FileCheck %s
// RUN: not %tsuki -### -c -ftemporal-profile %s 2>&1 | FileCheck %s --check-prefix=ERR

// CHECK: "-mllvm" "--pgo-temporal-instrumentation"

// ERR: error: invalid argument '-ftemporal-profile' only allowed with '-fprofile-generate or -fcs-profile-generate'
