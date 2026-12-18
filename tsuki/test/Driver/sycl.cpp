// RUN: %tsuki -### -fsycl -c %s 2>&1 | FileCheck %s --check-prefix=ENABLED
// RUN: %tsuki -### -fsycl %s 2>&1 | FileCheck %s --check-prefix=ENABLED
// RUN: %tsuki -### -fsycl -sycl-std=1.2.1 %s 2>&1 | FileCheck %s --check-prefix=ENABLED
// RUN: %tsuki -### -fsycl -sycl-std=121 %s 2>&1 | FileCheck %s --check-prefix=ENABLED
// RUN: %tsuki -### -fsycl -sycl-std=2017 %s 2>&1 | FileCheck %s --check-prefix=ENABLED
// RUN: %tsuki -### -fsycl -sycl-std=2020 %s 2>&1 | FileCheck %s --check-prefix=ENABLED
// RUN: %tsuki -### -fsycl -sycl-std=sycl-1.2.1 %s 2>&1 | FileCheck %s --check-prefix=ENABLED
// RUN: %tsuki -### -fno-sycl -fsycl %s 2>&1 | FileCheck %s --check-prefix=ENABLED
// RUN: %tsuki -### -sycl-std=2017 %s 2>&1 | FileCheck %s --check-prefix=DISABLED
// RUN: %tsukixx -### -fsycl %s 2>&1 | FileCheck %s --check-prefix=ENABLED
// RUN: %tsukixx -### -fno-sycl %s 2>&1 | FileCheck %s --check-prefix=DISABLED
// RUN: %tsukixx -### -fsycl -fno-sycl %s 2>&1 | FileCheck %s --check-prefix=DISABLED
// RUN: %tsukixx -### %s 2>&1 | FileCheck %s --check-prefix=DISABLED
// RUN: %tsuki_cl -### -fsycl -sycl-std=2017 -- %s 2>&1 | FileCheck %s --check-prefix=ENABLED
// RUN: %tsuki_cl -### -fsycl -- %s 2>&1 | FileCheck %s --check-prefix=ENABLED
// RUN: %tsuki_cl -### -- %s 2>&1 | FileCheck %s --check-prefix=DISABLED

// ENABLED: "-cc1"{{.*}} "-fsycl-is-device"
// ENABLED-SAME: "-sycl-std={{[-.sycl0-9]+}}"
// DISABLED-NOT: "-fsycl-is-device"
// DISABLED-NOT: "-sycl-std="

// RUN: %tsuki -### -fsycl  %s 2>&1 | FileCheck %s --check-prefix=DEFAULT
// RUN: %tsukixx -### -fsycl %s 2>&1 | FileCheck %s --check-prefix=DEFAULT
// RUN: %tsuki_cl -### -fsycl -- %s 2>&1 | FileCheck %s --check-prefix=DEFAULT

// DEFAULT: "-sycl-std=2020"

// RUN: %tsuki -### -fsycl -sycl-std=2017 --no-offloadlib -- %s 2>&1 | FileCheck %s --check-prefix=CHECK-NO-OFFLOADLIB
// RUN: %tsukixx -### -fsycl -sycl-std=2017 --no-offloadlib -- %s 2>&1 | FileCheck %s --check-prefix=CHECK-NO-OFFLOADLIB
// RUN: %tsuki_cl -### -fsycl -sycl-std=2017 --no-offloadlib -- %s 2>&1 | FileCheck %s --check-prefix=CHECK-NO-OFFLOADLIB
// CHECK-NO-OFFLOADLIB-NOT: warning: unknown argument ignored in tsuki-cl: '--no-offloadlib'

// Verify that -fsycl with a C input is an error (enforced in the frontend).
// RUN: not %tsuki -fsycl -x c %s 2>&1 | FileCheck %s --check-prefix=CHECK-C-INPUT
// CHECK-C-INPUT: error: invalid argument 'C' not allowed with '-fsycl'
