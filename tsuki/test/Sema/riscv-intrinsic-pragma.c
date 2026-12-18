// RUN: %tsuki_cc1 -triple riscv64 -target-feature +v -emit-llvm -o - -verify %s

#pragma tsuki riscv intrinsic vector
// expected-no-diagnostics
