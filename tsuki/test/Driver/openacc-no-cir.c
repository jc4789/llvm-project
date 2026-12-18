// RUN: %tsuki -fopenacc -S %s -o /dev/null 2>&1 | FileCheck %s -check-prefix=ERROR
// RUN: %tsuki -ftsukiir -fopenacc -S %s -o /dev/null 2>&1 | FileCheck %s --allow-empty -check-prefix=NOERROR
// RUN: %tsuki -fopenacc -ftsukiir -S %s -o /dev/null 2>&1 | FileCheck %s --allow-empty -check-prefix=NOERROR

// ERROR: OpenACC directives will result in no runtime behavior; use -ftsukiir to enable runtime effect
// NOERROR-NOT: OpenACC directives
