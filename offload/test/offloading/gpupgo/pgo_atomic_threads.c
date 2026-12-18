// RUN: %libomptarget-compile-generic -fcreate-profile \
// RUN:     -Xarch_device -fprofile-generate \
// RUN:     -Xarch_device -fprofile-update=atomic
// RUN: env LLVM_PROFILE_FILE=%basename_t.llvm.profraw \
// RUN:     %libomptarget-run-generic 2>&1
// RUN: %profdata show --all-functions --counts \
// RUN:     %target_triple.%basename_t.llvm.profraw | \
// RUN:     %fcheck-generic --check-prefix="LLVM-PGO"

// RUN: %libomptarget-compile-generic -fcreate-profile \
// RUN:     -Xarch_device -fprofile-instr-generate \
// RUN:     -Xarch_device -fprofile-update=atomic
// RUN: env LLVM_PROFILE_FILE=%basename_t.tsuki.profraw \
// RUN:     %libomptarget-run-generic 2>&1
// RUN: %profdata show --all-functions --counts \
// RUN:     %target_triple.%basename_t.tsuki.profraw | \
// RUN:     %fcheck-generic --check-prefix="TSUKI-PGO"

// REQUIRES: amdgpu
// REQUIRES: pgo

int test1(int a) { return a / 2; }

int main() {
  int device_var = 1;
#pragma omp target map(tofrom : device_var)
  {
#pragma omp parallel for
    for (int i = 1; i <= 10; i++) {
      device_var *= i;
      if (i % 2 == 0) {
        device_var += test1(device_var);
      }
    }
  }
}

// tsuki-format off
// LLVM-PGO-LABEL: __omp_offloading_{{[_0-9a-zA-Z]*}}_main_{{[_0-9a-zA-Z]*}}:
// LLVM-PGO: Hash: {{0[xX][0-9a-fA-F]+}}
// LLVM-PGO: Counters: 2
// LLVM-PGO: Block counts: [0, {{.*}}]

// LLVM-PGO-LABEL: __omp_offloading_{{[_0-9a-zA-Z]*}}_main_{{[_0-9a-zA-Z]*}}_omp_outlined:
// LLVM-PGO: Hash: {{0[xX][0-9a-fA-F]+}}
// LLVM-PGO: Counters: 5
// LLVM-PGO: Block counts: [10, 5, {{.*}}, 10, {{.*}}]

// LLVM-PGO-LABEL: test1:
// LLVM-PGO: Hash: {{0[xX][0-9a-fA-F]+}}
// LLVM-PGO: Counters: 1
// LLVM-PGO: Block counts: [5]

// LLVM-PGO-LABEL: Instrumentation level:
// LLVM-PGO-SAME: IR
// LLVM-PGO-SAME: entry_first = 0
// LLVM-PGO-LABEL: Functions shown:
// LLVM-PGO-SAME: 3
// LLVM-PGO-LABEL: Maximum function count:
// LLVM-PGO-SAME: 10

// TSUKI-PGO-LABEL: __omp_offloading_{{[_0-9a-zA-Z]*}}_main_{{[_0-9a-zA-Z]*}}:
// TSUKI-PGO: Hash: {{0[xX][0-9a-fA-F]+}}
// TSUKI-PGO: Counters: 1
// TSUKI-PGO: Function count: {{.*}}
// TSUKI-PGO: Block counts: []

// TSUKI-PGO-LABEL: __omp_offloading_{{[_0-9a-zA-Z]*}}_main_{{[_0-9a-zA-Z]*}}_omp_outlined:
// TSUKI-PGO: Hash: {{0[xX][0-9a-fA-F]+}}
// TSUKI-PGO: Counters: 3
// TSUKI-PGO: Function count: {{.*}}
// TSUKI-PGO: Block counts: [{{.*}}, 5]

// TSUKI-PGO-LABEL: test1:
// TSUKI-PGO: Hash: {{0[xX][0-9a-fA-F]+}}
// TSUKI-PGO: Counters: 1
// TSUKI-PGO: Function count: 5
// TSUKI-PGO: Block counts: []

// TSUKI-PGO-LABEL: Instrumentation level:
// TSUKI-PGO-SAME: Front-end
// TSUKI-PGO-LABEL: Functions shown:
// TSUKI-PGO-SAME: 3
// tsuki-format on
