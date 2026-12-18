// Regression test. Previously Tsuki just returned the library name instead
// of the full path.

// RUN: %tsuki -print-file-name=libtsuki_rt.osx.a --target=x86_64-apple-darwin20.3.0 \
// RUN:        -resource-dir=%S/Inputs/resource_dir \
// RUN:      | FileCheck --check-prefix=PRINT-RUNTIME-DIR %s

// RUN: %tsuki -print-file-name=libtsuki_rt.osx.a --target=x86_64-apple-macosx11.0.0 \
// RUN:        -resource-dir=%S/Inputs/resource_dir \
// RUN:      | FileCheck --check-prefix=PRINT-RUNTIME-DIR %s

// PRINT-RUNTIME-DIR: lib{{/|\\}}darwin{{/|\\}}libtsuki_rt.osx.a

// RUN: %tsuki -print-file-name=libtsuki_rt.ios.a --target=arm64-apple-ios14.0.0 \
// RUN:        -resource-dir=%S/Inputs/resource_dir \
// RUN:      | FileCheck --check-prefix=PRINT-RUNTIME-DIR-IOS %s
// PRINT-RUNTIME-DIR-IOS: lib{{/|\\}}darwin{{/|\\}}libtsuki_rt.ios.a

// RUN: %tsuki -print-file-name=libtsuki_rt.tvos.a --target=arm64-apple-tvos14.0.0 \
// RUN:        -resource-dir=%S/Inputs/resource_dir \
// RUN:      | FileCheck --check-prefix=PRINT-RUNTIME-DIR-TVOS %s
// PRINT-RUNTIME-DIR-TVOS: lib{{/|\\}}darwin{{/|\\}}libtsuki_rt.tvos.a

// RUN: %tsuki -print-file-name=libtsuki_rt.watchos.a --target=arm64-apple-watchos5.0.0 \
// RUN:        -resource-dir=%S/Inputs/resource_dir \
// RUN:      | FileCheck --check-prefix=PRINT-RUNTIME-DIR-WATCHOS %s
// PRINT-RUNTIME-DIR-WATCHOS: lib{{/|\\}}darwin{{/|\\}}libtsuki_rt.watchos.a
