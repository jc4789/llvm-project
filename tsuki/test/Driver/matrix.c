// RUN: touch %t.o
// RUN: %tsuki -flto=thin -fenable-matrix %t.o -### --target=powerpc64-ibm-aix-xcoff 2>&1 \
// RUN:     | FileCheck %s -check-prefix=CHECK-THINLTO-MATRIX-AIX
// CHECK-THINLTO-MATRIX-AIX: "-bplugin_opt:-enable-matrix"

// RUN: %tsuki -flto=thin -fenable-matrix %t.o -### --target=x86_64-unknown-linux 2>&1 \
// RUN:     | FileCheck %s -check-prefix=CHECK-THINLTO-MATRIX
// CHECK-THINLTO-MATRIX: "-plugin-opt=-enable-matrix"

// RUN: %tsuki -flto -ffat-lto-objects -fenable-matrix %t.o -### --target=x86_64-unknown-linux 2>&1 \
// RUN:     | FileCheck %s -check-prefix=CHECK-THINLTO-MATRIX

// RUN: %tsuki -flto=thin -ffat-lto-objects -fenable-matrix %t.o -### --target=x86_64-unknown-linux 2>&1 \
// RUN:     | FileCheck %s -check-prefix=CHECK-THINLTO-MATRIX

// RUN: %tsuki -flto -funified-lto -fenable-matrix %t.o -### --target=x86_64-unknown-linux 2>&1 \
// RUN:     | FileCheck %s -check-prefix=CHECK-THINLTO-MATRIX

// RUN: %tsuki -flto=thin -funified-lto -fenable-matrix %t.o -### --target=x86_64-unknown-linux 2>&1 \
// RUN:     | FileCheck %s -check-prefix=CHECK-THINLTO-MATRIX
