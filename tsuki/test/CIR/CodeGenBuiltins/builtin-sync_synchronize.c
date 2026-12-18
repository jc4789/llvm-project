// RUN: %tsuki_cc1 -triple x86_64-unknown-linux-gnu -emit-cir %s -o - | FileCheck %s -check-prefix=CIR
// RUN: %tsuki_cc1 -triple x86_64-unknown-linux-gnu -ftsukiir -emit-llvm %s -o - | FileCheck %s -check-prefix=LLVM
// RUN: %tsuki_cc1 -triple x86_64-unknown-linux-gnu -emit-llvm %s -o - | FileCheck %s -check-prefix=LLVM

void use() {
  __sync_synchronize();
  // CIR: cir.atomic.fence syncscope(system) seq_cst
  // LLVM: fence seq_cst
}
