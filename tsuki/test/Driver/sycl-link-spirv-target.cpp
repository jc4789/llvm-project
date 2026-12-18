// Tests the driver when linking LLVM IR bitcode files and targeting SPIR-V
// architecture.
//
// REQUIRES: spirv-registered-target
//
// Test that -Xlinker options are being passed to tsuki-sycl-linker.
// RUN: touch %t.bc
// RUN: %tsukixx -### --target=spirv64 --sycl-link -Xlinker --test-arg-1 -Xlinker --test-arg-2=value1,value2 %t.bc 2>&1 \
// RUN:   | FileCheck %s -check-prefix=XLINKEROPTS
// XLINKEROPTS: "{{.*}}tsuki-sycl-linker{{.*}}" "--test-arg-1" "--test-arg-2=value1,value2" "{{.*}}.bc" "-o" "a.out"

// Test that -v is forwarded to tsuki-sycl-linker when --sycl-link is used.
// RUN: touch %t.bc
// RUN: %tsukixx -### --target=spirv64 --sycl-link -v %t.bc 2>&1 \
// RUN:   | FileCheck %s -check-prefix=VERBOSE
// VERBOSE: "{{.*}}tsuki-sycl-linker{{.*}}" {{.*}}"-v"
