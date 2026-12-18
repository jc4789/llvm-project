// Check that these simple command lines for listing LLVM options are supported,
// as claimed by 'tsuki-linker-wrapper --help'.

// RUN: tsuki-linker-wrapper -mllvm --help 2>&1 | FileCheck %s
// RUN: tsuki-linker-wrapper --offload-opt=--help 2>&1 | FileCheck %s

// Look for a few options supported only after -mllvm and --offload-opt.
//     CHECK: OPTIONS:
// CHECK-DAG: --passes=<string>
// CHECK-DAG: --load-pass-plugin=<string>
