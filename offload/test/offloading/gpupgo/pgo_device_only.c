// RUN: %libomptarget-compile-generic -fcreate-profile \
// RUN:     -Xarch_device -fprofile-generate
// RUN: env LLVM_PROFILE_FILE=%basename_t.llvm.profraw \
// RUN:     %libomptarget-run-generic 2>&1
// RUN: %profdata show --all-functions --counts \
// RUN:     %target_triple.%basename_t.llvm.profraw | \
// RUN:     %fcheck-generic --check-prefix="LLVM-PGO"

// RUN: %libomptarget-compile-generic -fcreate-profile \
// RUN:     -Xarch_device -fprofile-instr-generate
// RUN: env LLVM_PROFILE_FILE=%basename_t.tsuki.profraw \
// RUN:     %libomptarget-run-generic 2>&1
// RUN: %profdata show --all-functions --counts \
// RUN:     %target_triple.%basename_t.tsuki.profraw | \
// RUN:     %fcheck-generic --check-prefix="TSUKI-PGO"

// REQUIRES: amdgpu
// REQUIRES: pgo

int test1(int a) { return a / 2; }
int test2(int a) { return a * 2; }

int main() {
  int m = 2;
#pragma omp target
  {
    for (int i = 0; i < 10; i++) {
      m = test1(m);
      for (int j = 0; j < 2; j++) {
        m = test2(m);
      }
    }
  }
}

// LLVM-PGO-LABEL: __omp_offloading_{{[_0-9a-zA-Z]*}}_main_{{[_0-9a-zA-Z]*}}:
// LLVM-PGO: Hash: {{0[xX][0-9a-fA-F]+}}
// LLVM-PGO: Counters: 4
// LLVM-PGO: Block counts: [20, 10, {{.*}}, 1]

// LLVM-PGO-LABEL: test1:
// LLVM-PGO: Hash: {{0[xX][0-9a-fA-F]+}}
// LLVM-PGO: Counters: 1
// LLVM-PGO: Block counts: [10]

// LLVM-PGO-LABEL: test2:
// LLVM-PGO: Hash: {{0[xX][0-9a-fA-F]+}}
// LLVM-PGO: Counters: 1
// LLVM-PGO: Block counts: [20]

// LLVM-PGO-LABEL: Instrumentation level:
// LLVM-PGO-SAME: IR
// LLVM-PGO-SAME: entry_first = 0
// LLVM-PGO-LABEL: Functions shown:
// LLVM-PGO-SAME: 3
// LLVM-PGO-LABEL: Maximum function count:
// LLVM-PGO-SAME: 20

// TSUKI-PGO-LABEL: __omp_offloading_{{[_0-9a-zA-Z]*}}_main_{{[_0-9a-zA-Z]*}}:
// TSUKI-PGO: Hash: {{0[xX][0-9a-fA-F]+}}
// TSUKI-PGO: Block counts: [10, 20]

// TSUKI-PGO-LABEL: test1:
// TSUKI-PGO: Hash: {{0[xX][0-9a-fA-F]+}}
// TSUKI-PGO: Counters: 1
// TSUKI-PGO: Function count: 10
// TSUKI-PGO: Block counts: []

// TSUKI-PGO-LABEL: test2:
// TSUKI-PGO: Hash: {{0[xX][0-9a-fA-F]+}}
// TSUKI-PGO: Counters: 1
// TSUKI-PGO: Function count: 20
// TSUKI-PGO: Block counts: []

// TSUKI-PGO-LABEL: Instrumentation level:
// TSUKI-PGO-SAME: Front-end
// TSUKI-PGO-LABEL: Functions shown:
// TSUKI-PGO-SAME: 3
// TSUKI-PGO-LABEL: Maximum internal block count:
// TSUKI-PGO-SAME: 20
