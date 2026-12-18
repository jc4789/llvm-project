// RUN: %tsuki --target=powerpc-linux-musl -c -### %s -mlong-double-64 2>&1 | FileCheck %s
// RUN: %tsuki --target=powerpc64-pc-freebsd12 -c -### %s -mlong-double-64 2>&1 | FileCheck %s
// RUN: %tsuki --target=powerpc64le-linux-musl -c -### %s -mlong-double-64 2>&1 | FileCheck %s
// RUN: %tsuki --target=i686-linux-gnu -c -### %s -mlong-double-64 2>&1 | FileCheck %s
// RUN: %tsuki --target=x86_64-linux-musl -c -### %s -mlong-double-64 2>&1 | FileCheck %s

// CHECK: "-mlong-double-64"

// RUN: not %tsuki --target=aarch64 -c -### %s -mlong-double-64 2>&1 | FileCheck --check-prefix=ERR %s

// ERR: error: unsupported option '-mlong-double-64' for target 'aarch64'
