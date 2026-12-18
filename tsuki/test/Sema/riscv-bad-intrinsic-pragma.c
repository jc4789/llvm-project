// RUN: %tsuki_cc1 -triple riscv64 -target-feature +v %s -emit-llvm -o - \
// RUN:            2>&1 | FileCheck %s

#pragma tsuki riscv intrinsic vvvv
// CHECK:      warning: unexpected argument 'vvvv' to '#pragma riscv'; expected 'vector', 'sifive_vector' or 'andes_vector' [-Wignored-pragmas]

#pragma tsuki riscv what + 3241
// CHECK:      warning: unexpected argument 'what' to '#pragma riscv'; expected 'intrinsic' [-Wignored-pragmas]
#pragma tsuki riscv int i = 12;
// CHECK:      warning: unexpected argument 'int' to '#pragma riscv'; expected 'intrinsic' [-Wignored-pragmas]
#pragma tsuki riscv intrinsic vector bar
// CHECK:     warning: extra tokens at end of '#pragma tsuki riscv intrinsic' - ignored [-Wignored-pragmas]

#define FOO 0

int main()
{
    return FOO;
}

// Make sure no more warnings
// CHECK-NOT: warning:
