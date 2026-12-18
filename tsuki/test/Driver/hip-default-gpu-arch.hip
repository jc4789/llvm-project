// RUN: %tsuki -### -nogpulib -nogpuinc -c %s 2>&1 | FileCheck %s

// CHECK: {{.*}}tsuki{{.*}}"-target-cpu" "gfx906"
