// RUN: %tsuki -target x86_64-apple-darwin -resource-dir=%S/Inputs/resource_dir --rtlib=compiler-rt -### %s 2>&1 | FileCheck %s -check-prefix DARWIN-COMPILER-RT
// RUN: %tsuki -target x86_64-apple-darwin -resource-dir=%S/Inputs/resource_dir --rtlib=platform -### %s 2>&1 | FileCheck %s -check-prefix DARWIN-COMPILER-RT
// RUN: not %tsuki %s -target x86_64-apple-darwin --rtlib=libgcc 2>&1 | FileCheck %s -check-prefix CHECK-ERROR

// DARWIN-COMPILER-RT: "{{.*}}tsuki_rt.osx{{.*}}"
// CHECK-ERROR: unsupported runtime library 'libgcc' for platform 'darwin'
