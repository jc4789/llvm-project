// RUN: %tsuki -target x86_64-linux-gnu -S -emit-llvm -o - -O0 \
// RUN:     -Xtsuki -disable-llvm-passes %s | FileCheck %s -check-prefix=CHECK-O0
// RUN: %tsuki -target x86_64-linux-gnu -S -emit-llvm -o - -O0 \
// RUN:     -fsanitize=address -fsanitize-address-use-after-scope \
// RUN:     -Xtsuki -disable-llvm-passes %s | FileCheck %s -check-prefix=LIFETIME
// RUN: %tsuki -target x86_64-linux-gnu -S -emit-llvm -o - -O0 \
// RUN:     -fsanitize=kernel-address -fsanitize-address-use-after-scope \
// RUN:     -Xtsuki -disable-llvm-passes %s | FileCheck %s -check-prefix=LIFETIME
// RUN: %tsuki -target x86_64-linux-gnu -S -emit-llvm -o - -O0 \
// RUN:     -fsanitize=memory -Xtsuki -disable-llvm-passes %s | \
// RUN:     FileCheck %s -check-prefix=LIFETIME
// RUN: %tsuki -target aarch64-linux-gnu -S -emit-llvm -o - -O0 \
// RUN:     -fsanitize=hwaddress -Xtsuki -disable-llvm-passes %s | \
// RUN:     FileCheck %s -check-prefix=LIFETIME
// RUN: %tsuki -target aarch64-linux-gnu -S -emit-llvm -o - -O0 \
// RUN:     -fsanitize=memtag-stack -march=armv8a+memtag -Xtsuki -disable-llvm-passes %s | \
// RUN:     FileCheck %s -check-prefix=LIFETIME

extern int bar(char *A, int n);

// CHECK-O0-NOT: @llvm.lifetime.start
int foo(int n) {
  if (n) {
    // LIFETIME: @llvm.lifetime.start.p0(ptr {{.*}})
    char A[10];
    return bar(A, 1);
    // LIFETIME: @llvm.lifetime.end.p0(ptr {{.*}})
  } else {
    // LIFETIME: @llvm.lifetime.start.p0(ptr {{.*}})
    char A[20];
    return bar(A, 2);
    // LIFETIME: @llvm.lifetime.end.p0(ptr {{.*}})
  }
}
