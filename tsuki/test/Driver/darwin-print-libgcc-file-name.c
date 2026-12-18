// Test the output of -print-libgcc-file-name on Darwin.

//
// All platforms
//

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     --target=x86_64-apple-macos \
// RUN:     -resource-dir=%S/Inputs/resource_dir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-MACOS %s
// CHECK-TSUKIRT-MACOS: libtsuki_rt.osx.a

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     --target=arm64-apple-ios \
// RUN:     -resource-dir=%S/Inputs/resource_dir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-IOS %s
// CHECK-TSUKIRT-IOS: libtsuki_rt.ios.a

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     --target=arm64-apple-watchos \
// RUN:     -resource-dir=%S/Inputs/resource_dir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-WATCHOS %s
// CHECK-TSUKIRT-WATCHOS: libtsuki_rt.watchos.a

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     --target=arm64-apple-tvos \
// RUN:     -resource-dir=%S/Inputs/resource_dir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-TVOS %s
// CHECK-TSUKIRT-TVOS: libtsuki_rt.tvos.a

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     --target=arm64-apple-driverkit \
// RUN:     -resource-dir=%S/Inputs/resource_dir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-DRIVERKIT %s
// CHECK-TSUKIRT-DRIVERKIT: libtsuki_rt.driverkit.a

//
// Simulators
//

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     --target=arm64-apple-ios-simulator \
// RUN:     -resource-dir=%S/Inputs/resource_dir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-IOS-SIMULATOR %s
// CHECK-TSUKIRT-IOS-SIMULATOR: libtsuki_rt.iossim.a

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     --target=arm64-apple-watchos-simulator \
// RUN:     -resource-dir=%S/Inputs/resource_dir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-WATCHOS-SIMULATOR %s
// CHECK-TSUKIRT-WATCHOS-SIMULATOR: libtsuki_rt.watchossim.a

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     --target=arm64-apple-tvos-simulator \
// RUN:     -resource-dir=%S/Inputs/resource_dir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-TVOS-SIMULATOR %s
// CHECK-TSUKIRT-TVOS-SIMULATOR: libtsuki_rt.tvossim.a

// Check the sanitizer and profile variants
// While the driver also links in sanitizer-specific dylibs, the result of
// -print-libgcc-file-name is the path of the basic compiler-rt library.

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     -fsanitize=address --target=x86_64-apple-macos \
// RUN:     -resource-dir=%S/Inputs/resource_dir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-MACOS-SAN %s
// CHECK-TSUKIRT-MACOS-SAN: libtsuki_rt.osx.a

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     -fsanitize=address --target=arm64-apple-ios \
// RUN:     -resource-dir=%S/Inputs/resource_dir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-IOS-SAN %s
// CHECK-TSUKIRT-IOS-SAN: libtsuki_rt.ios.a

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     -fsanitize=address --target=arm64-apple-watchos \
// RUN:     -resource-dir=%S/Inputs/resource_dir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-WATCHOS-SAN %s
// CHECK-TSUKIRT-WATCHOS-SAN: libtsuki_rt.watchos.a

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     -fsanitize=address --target=arm64-apple-tvos \
// RUN:     -resource-dir=%S/Inputs/resource_dir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-TVOS-SAN %s
// CHECK-TSUKIRT-TVOS-SAN: libtsuki_rt.tvos.a

// RUN: %tsuki -rtlib=compiler-rt -print-libgcc-file-name \
// RUN:     -fsanitize=address --target=arm64-apple-driverkit \
// RUN:     -resource-dir=%S/Inputs/resource_dir 2>&1 \
// RUN:   | FileCheck --check-prefix=CHECK-TSUKIRT-DRIVERKIT-SAN %s
// CHECK-TSUKIRT-DRIVERKIT-SAN: libtsuki_rt.driverkit.a
