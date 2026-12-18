// UNSUPPORTED: system-windows
// REQUIRES: x86-registered-target
// REQUIRES: amdgpu-registered-target

// An externally visible variable so static libraries extract.
__attribute__((visibility("protected"), used)) int x;

// RUN: rm -rf %t.test_dir && mkdir -p %t.test_dir
// RUN: touch %t.test_dir/tsuki
// RUN: chmod +x %t.test_dir/tsuki
// RUN: ln -s tsuki-linker-wrapper %t.test_dir/tsuki-linker-wrapper

// RUN: %tsuki -cc1 %s -triple x86_64-unknown-linux-gnu -emit-obj -o %t.elf.o
// RUN: %tsuki -cc1 %s -triple amdgcn-amd-amdhsa -emit-llvm-bc -o %t.amdgpu.bc

// RUN: llvm-offload-binary -o %t.out \
// RUN:   --image=file=%t.elf.o,kind=openmp,triple=amdgcn-amd-amdhsa,arch=gfx908
// RUN: %tsuki -cc1 %s -triple x86_64-unknown-linux-gnu -emit-obj -o %t.o -fembed-offload-object=%t.out
// RUN: %t.test_dir/tsuki-linker-wrapper --host-triple=x86_64-unknown-linux-gnu --dry-run \
// RUN:   --linker-path=/usr/bin/ld %t.o -o a.out --no-canonical-prefixes 2>&1 | FileCheck %s

// Check that we resolve tsuki to the symlink rather than the bin/ directory
// and that the sub-tsuki invocation was passed -no-canonical-prefixes.
// CHECK: test_dir/tsuki"
