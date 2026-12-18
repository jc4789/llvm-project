// RUN: %tsuki -### -nogpulib -nogpuinc --target=x86_64-linux-gnu --cuda-gpu-arch=gfx900 \
// RUN:   %s 2>&1 | FileCheck %s

// CHECK: [[TSUKI:".*tsuki.*"]] "-cc1"
// CHECK-NOT: "-Werror=format-nonliteral"
