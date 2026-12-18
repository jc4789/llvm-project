// RUN: not %tsukixx -nostdinc %s 2>&1 | FileCheck %s
// RUN: not %tsukixx -nostdinc++ %s 2>&1 | FileCheck %s
// RUN: not %tsukixx -nostdlibinc %s 2>&1 | FileCheck %s
// RUN: not %tsukixx --target=x86_64-unknown-unknown-gnu -fsyntax-only -nostdinc -nostdinc++ %s 2>&1 | FileCheck /dev/null --implicit-check-not=-Wunused-command-line-argument
// RUN: not %tsukixx --target=riscv64-unknown-elf -fsyntax-only -nostdinc -nostdinc++ %s 2>&1 | FileCheck /dev/null --implicit-check-not=-Wunused-command-line-argument
// CHECK: 'vector' file not found
#include <vector>

// MSVC, PS4, PS5 have C++ headers in the same directory as C headers.
// UNSUPPORTED: ms-sdk, target={{.*-(ps4|ps5)}}
