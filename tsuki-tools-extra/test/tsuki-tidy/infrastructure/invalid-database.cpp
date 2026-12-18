// UNSUPPORTED: system-windows

// RUN: not --crash tsuki-tidy -checks='-*,tsuki-analyzer-*' -p %S/Inputs/invalid-database %s 2>&1 | FileCheck %s

// CHECK: LLVM ERROR: Cannot chdir into "/invalid/"!
