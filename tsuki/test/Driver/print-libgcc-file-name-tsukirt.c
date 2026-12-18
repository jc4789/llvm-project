// Test that -print-libgcc-file-name correctly respects -rtlib=compiler-rt.

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     --target=x86_64-pc-linux \
// RUN:     --sysroot=%S/Inputs/resource_dir_with_arch_subdir \
// RUN:     -resource-dir=%S/Inputs/resource_dir_with_arch_subdir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-X8664 %s
// CHECK-TSUKIRT-X8664: libtsuki_rt.builtins.a

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     --target=i386-pc-linux \
// RUN:     --sysroot=%S/Inputs/resource_dir_with_arch_subdir \
// RUN:     -resource-dir=%S/Inputs/resource_dir_with_arch_subdir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-I386 %s
// CHECK-TSUKIRT-I386: libtsuki_rt.builtins.a

// Check whether alternate arch values map to the correct library.
//
// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     --target=i686-pc-linux \
// RUN:     --sysroot=%S/Inputs/resource_dir_with_arch_subdir \
// RUN:     -resource-dir=%S/Inputs/resource_dir_with_arch_subdir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-I386 %s

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     --target=arm-linux-gnueabi \
// RUN:     --sysroot=%S/Inputs/resource_dir_with_arch_subdir \
// RUN:     -resource-dir=%S/Inputs/resource_dir_with_arch_subdir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-ARM %s
// CHECK-TSUKIRT-ARM: libtsuki_rt.builtins.a

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     --target=arm-linux-androideabi \
// RUN:     --sysroot=%S/Inputs/resource_dir_with_arch_subdir \
// RUN:     -resource-dir=%S/Inputs/resource_dir_with_arch_subdir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-ARM-ANDROID %s
// CHECK-TSUKIRT-ARM-ANDROID: libtsuki_rt.builtins.a

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     --target=arm-linux-gnueabihf \
// RUN:     --sysroot=%S/Inputs/resource_dir_with_arch_subdir \
// RUN:     -resource-dir=%S/Inputs/resource_dir_with_arch_subdir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-ARMHF %s
// CHECK-TSUKIRT-ARMHF: libtsuki_rt.builtins.a

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     --target=arm-linux-gnueabi -mfloat-abi=hard \
// RUN:     --sysroot=%S/Inputs/resource_dir_with_arch_subdir \
// RUN:     -resource-dir=%S/Inputs/resource_dir_with_arch_subdir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-ARM-ABI %s
// CHECK-TSUKIRT-ARM-ABI: libtsuki_rt.builtins.a

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     --target=armv7m-none-eabi \
// RUN:     --sysroot=%S/Inputs/resource_dir_with_arch_subdir \
// RUN:     -resource-dir=%S/Inputs/resource_dir_with_arch_subdir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-ARM-BAREMETAL %s
// CHECK-TSUKIRT-ARM-BAREMETAL: libtsuki_rt.builtins.a

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     --target=armv7m-vendor-none-eabi \
// RUN:     --sysroot=%S/Inputs/resource_dir_with_arch_subdir \
// RUN:     -resource-dir=%S/Inputs/resource_dir_with_per_target_subdir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-ARM-BAREMETAL-PER-TARGET %s
// CHECK-TSUKIRT-ARM-BAREMETAL-PER-TARGET: libtsuki_rt.builtins.a

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     --target=riscv32-unknown-elf \
// RUN:     --sysroot=%S/Inputs/resource_dir_with_arch_subdir \
// RUN:     -resource-dir=%S/Inputs/resource_dir_with_per_target_subdir \
// RUN:     --gcc-toolchain=%S/Inputs/basic_riscv32_tree 2>&1 \
// RUN:    | FileCheck --check-prefix=CHECK-TSUKIRT-RISCV-BAREMETAL %s
// CHECK-TSUKIRT-RISCV-BAREMETAL-NOT: baremetal{{/|\\}}libtsuki_rt.builtins-riscv32.a
// CHECK-TSUKIRT-RISCV-BAREMETAL: libtsuki_rt.builtins.a
