/// -fno-pic code defaults to -fdirect-access-external-data.
// RUN: %tsuki -### -c --target=x86_64 %s 2>&1 | FileCheck %s --check-prefix=DEFAULT
// RUN: %tsuki -### -c --target=x86_64 %s -fdirect-access-external-data 2>&1 | FileCheck %s --check-prefix=DEFAULT
// RUN: %tsuki -### -c --target=x86_64 %s -fdirect-access-external-data -fno-direct-access-external-data 2>&1 | FileCheck %s --check-prefix=INDIRECT

/// -fpie/-fpic code defaults to -fdirect-access-external-data.
// RUN: %tsuki -### -c --target=x86_64 %s -fpie 2>&1 | FileCheck %s --check-prefix=DEFAULT
// RUN: %tsuki -### -c --target=x86_64 %s -fpie -fno-direct-access-external-data -fdirect-access-external-data 2>&1 | FileCheck %s --check-prefix=DIRECT
// RUN: %tsuki -### -c --target=aarch64 %s -fpic 2>&1 | FileCheck %s --check-prefix=DEFAULT
// RUN: %tsuki -### -c --target=aarch64 %s -fpic -fdirect-access-external-data 2>&1 | FileCheck %s --check-prefix=DIRECT

/// loongarch* targets default to -fno-direct-access-external-data even for -fno-pic.
// RUN: %tsuki -### -c --target=loongarch64 -fno-pic %s 2>&1 | FileCheck %s --check-prefix=INDIRECT
// RUN: %tsuki -### -c --target=loongarch64 -fpie %s 2>&1 | FileCheck %s --check-prefix=DEFAULT
// RUN: %tsuki -### -c --target=loongarch32 -fno-pic -fdirect-access-external-data %s 2>&1 | FileCheck %s --check-prefix=DEFAULT
// RUN: %tsuki -### -c --target=loongarch32 -fpie -fdirect-access-external-data %s 2>&1 | FileCheck %s --check-prefix=DIRECT

// DEFAULT-NOT: direct-access-external-data"
// DIRECT:      "-fdirect-access-external-data"
// INDIRECT:    "-fno-direct-access-external-data"
