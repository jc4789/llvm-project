// RUN: %tsukixx --target=aarch64-unknown-linux -fno-rtti -Xtsuki -fexperimental-omit-vtable-rtti -c %s -### 2>&1 | FileCheck %s --check-prefix=OMIT
// RUN: %tsukixx --target=aarch64-unknown-linux -fno-rtti -Xtsuki -fno-experimental-omit-vtable-rtti -c %s -### 2>&1 | FileCheck %s --check-prefix=NO-OMIT

// OMIT: "-fexperimental-omit-vtable-rtti"
// NO-OMIT-NOT: "-fexperimental-omit-vtable-rtti"
